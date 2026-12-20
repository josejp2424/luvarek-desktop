// SPDX-License-Identifier: GPL-3.0-or-later
// Luvarek System Monitor (0.1.4-17). The window of the GTK3 Essora Monitor in Qt6:
// tabs Disk, Memory and Processes (+ Network). Disk health is read as root with
// luvarek-disk-probe (luvarek-smart, no smartctl/hdsentinel) as soon as the program
// opens, so the window is complete from the start. One instance per user and display.
#include "appearance.hpp"
#include "core.hpp"
#include "i18n.hpp"
#include "monitor.hpp"
#include "widgets.hpp"

#include <QApplication>
#include <QCloseEvent>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMessageBox>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <unistd.h>

using luvarek::ltr;
using namespace luvarek::monitor;

namespace
{
QIcon themeIcon(std::initializer_list<const char *> names)
{
    for (auto n : names)
        if (QIcon::hasThemeIcon(QLatin1String(n)))
            return QIcon::fromTheme(QLatin1String(n));
    return {};
}

class Window : public QWidget
{
public:
    Window()
    {
        setWindowTitle(ltr("Luvarek System Monitor"));
        setWindowIcon(QIcon::fromTheme(QStringLiteral("luvarek-system-monitor"),
                                       QIcon::fromTheme(QStringLiteral("utilities-system-monitor"))));
        auto v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        header_ = new TabHeader;
        stack_ = new QStackedWidget;
        disk_ = new DiskTab;
        memory_ = new MemoryTab;
        processes_ = new ProcessTab;
        network_ = new NetworkTab;
        auto tabs = header_->tabs();
        tabs->addTab(themeIcon({"drive-harddisk", "drive-harddisk-symbolic"}), ltr("Disk"));
        tabs->addTab(themeIcon({"media-memory", "media-flash", "computer"}), ltr("Memory"));
        tabs->addTab(themeIcon({"utilities-system-monitor", "system-run"}), ltr("Processes"));
        tabs->addTab(themeIcon({"network-workgroup", "network-wired", "network-transmit-receive"}), ltr("Network"));
        for (QWidget *w : {static_cast<QWidget *>(disk_), static_cast<QWidget *>(memory_),
                           static_cast<QWidget *>(processes_), static_cast<QWidget *>(network_)})
            stack_->addWidget(w);
        auto about = new QToolButton;
        about->setIcon(themeIcon({"help-about-symbolic", "help-about"}));
        about->setAutoRaise(true);
        about->setToolTip(ltr("About"));
        connect(about, &QToolButton::clicked, this, [this] { showAbout(); });
        header_->setActionWidget(about);
        v->addWidget(header_);
        v->addWidget(stack_, 1);

        auto &s = uiSettings();
        resize(s.value("window/width", 1000).toInt(), s.value("window/height", 740).toInt());
        int page = std::clamp(s.value("window/page", 0).toInt(), 0, 3);
        tabs->setCurrentIndex(page);
        stack_->setCurrentIndex(page);
        connect(tabs, &QTabBar::currentChanged, this,
                [this](int i)
                {
                    stack_->setCurrentIndex(i);
                    uiSettings().setValue("window/page", i);
                    applyActivity();
                });
    }

    void present()
    {
        show();
        raise();
        activateWindow();
    }

    bool selfTest = false;

protected:
    void showEvent(QShowEvent *e) override
    {
        QWidget::showEvent(e);
        applyActivity();
        if (!readOnce_ && !selfTest)
        {
            // As soon as the program opens: ask for authorization and read every disk
            // as root, so every tab and the tray tooltip have complete data.
            readOnce_ = true;
            QTimer::singleShot(250, this, [this] { disk_->readSmart(); });
        }
    }
    void hideEvent(QHideEvent *e) override
    {
        QWidget::hideEvent(e);
        applyActivity();
    }
    void closeEvent(QCloseEvent *e) override
    {
        if (!isMaximized())
        {
            uiSettings().setValue("window/width", width());
            uiSettings().setValue("window/height", height());
        }
        QWidget::closeEvent(e);
    }

private:
    TabHeader *header_;
    QStackedWidget *stack_;
    DiskTab *disk_;
    MemoryTab *memory_;
    ProcessTab *processes_;
    NetworkTab *network_;
    bool readOnce_ = false;

    // Only the tab on screen samples, and nothing while the window is hidden.
    void applyActivity()
    {
        bool visible = isVisible();
        int page = stack_->currentIndex();
        disk_->setActive(visible && page == 0);
        memory_->setActive(visible && page == 1);
        processes_->setActive(visible && page == 2);
        network_->setActive(visible && page == 3);
    }

    void showAbout()
    {
        QMessageBox box(this);
        box.setWindowTitle(ltr("About"));
        box.setIconPixmap(windowIcon().pixmap(64, 64));
        box.setText("<b>" + ltr("Luvarek System Monitor").toHtmlEscaped() + "</b> " + QStringLiteral(LUVAREK_MONITOR_VERSION));
        box.setInformativeText(
            ltr("Disk health, memory, swap/zram and process monitor for Luvarek.") + "<br><br>" +
            ltr("Disk health is read with luvarek-smart, Luvarek's own library: no smartctl or hdsentinel.")
                .toHtmlEscaped() +
            "<br><br><a href=\"https://www.essora.org\">https://www.essora.org</a><br>© 2026 Essora Project · GPL-3.0-or-later");
        box.setTextFormat(Qt::RichText);
        box.exec();
    }
};

QString instanceName()
{
    QString display = qEnvironmentVariable("DISPLAY");
    display.replace(':', '_').replace('/', '_');
    return QStringLiteral("luvarek-system-monitor-%1-%2").arg(getuid()).arg(display);
}
} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("luvarek-system-monitor"));
    luvarek::setupApplication();
    luvarek::installAppearance(app);
    luvarek::followAppearance();
    const QStringList args = app.arguments();
    const bool selfTest = args.contains(QStringLiteral("--self-test"));

    // One instance: a second launch (panel click, menu) raises the first window.
    QLocalServer server;
    if (!selfTest)
    {
        QLocalSocket probe;
        probe.connectToServer(instanceName());
        if (probe.waitForConnected(300))
        {
            probe.write("show\n");
            probe.waitForBytesWritten(300);
            return 0;
        }
        QLocalServer::removeServer(instanceName());
        server.setSocketOptions(QLocalServer::UserAccessOption);
        server.listen(instanceName());
    }

    Window w;
    w.selfTest = selfTest;
    QObject::connect(&server, &QLocalServer::newConnection, &w,
                     [&]
                     {
                         while (auto c = server.nextPendingConnection())
                         {
                             QObject::connect(c, &QLocalSocket::disconnected, c, &QObject::deleteLater);
                             w.present();
                         }
                     });
    int page = args.indexOf(QStringLiteral("--page"));
    if (page >= 0 && page + 1 < args.size())
        if (auto tabs = w.findChild<QTabBar *>())
            tabs->setCurrentIndex(args[page + 1].toInt());
    w.present();
    if (selfTest)
    {
        QTimer::singleShot(1500, &app, [&] { app.quit(); });
        return app.exec();
    }
    return app.exec();
}
