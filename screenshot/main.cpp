// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-screenshot (dev26): Print = whole screen, Alt+Print = active window,
// Shift+Print = area. Saves a PNG in Pictures/Screenshots (or the folder chosen in
// Config), copies it to the clipboard and says so in a notification.
#include "sessionsettings.hpp"
#include "recorder.hpp"
#include "MainWindow.h"
#include "StudioSupport.h"
#include <QScrollArea>
#include <QMessageBox>
#include <QTabWidget>
#include "appearance.hpp"
#include "core.hpp"
#include "../core/i18n.hpp"
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QSpinBox>
#include <QSizePolicy>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <algorithm>
#include <cstring>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QWidget>
#include <cstdlib>
#include <iostream>
#include <xcb/xcb.h>

namespace
{
QRect virtualDesktop()
{
    QRect r;
    for (auto *s : QGuiApplication::screens())
        r = r.united(s->geometry());
    return r;
}
QPixmap grab(const QRect &area)
{
    // On X11, grabbing window 0 grabs the root window: everything that is on screen,
    // compositor effects included.
    auto *screen = QGuiApplication::primaryScreen();
    return screen && !area.isEmpty() ? screen->grabWindow(0, area.x(), area.y(), area.width(),
                                                        area.height()) : QPixmap();
}

// The active window's frame (with its title bar) in root coordinates.
QRect activeWindowFrame()
{
    xcb_connection_t *c = xcb_connect(nullptr, nullptr);
    if (!c || xcb_connection_has_error(c))
    {
        if (c) xcb_disconnect(c);
        return {};
    }
    const xcb_window_t root = xcb_setup_roots_iterator(xcb_get_setup(c)).data->root;
    auto atom = [&](const char *name)
    {
        auto *r = xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, strlen(name), name), nullptr);
        const xcb_atom_t a = r ? r->atom : XCB_ATOM_NONE;
        std::free(r);
        return a;
    };
    QRect rect;
    auto *prop = xcb_get_property_reply(
        c, xcb_get_property(c, 0, root, atom("_NET_ACTIVE_WINDOW"), XCB_ATOM_WINDOW, 0, 1),
        nullptr);
    xcb_window_t w = (prop && xcb_get_property_value_length(prop) >= 4)
                         ? *static_cast<xcb_window_t *>(xcb_get_property_value(prop))
                         : XCB_WINDOW_NONE;
    std::free(prop);
    // Walk up to the child of the root: the window manager's frame.
    for (int depth = 0; w != XCB_WINDOW_NONE && depth < 16; ++depth)
    {
        auto *tree = xcb_query_tree_reply(c, xcb_query_tree(c, w), nullptr);
        if (!tree)
            break;
        const xcb_window_t parent = tree->parent;
        std::free(tree);
        if (parent == root || parent == XCB_WINDOW_NONE)
            break;
        w = parent;
    }
    if (w != XCB_WINDOW_NONE)
        if (auto *g = xcb_get_geometry_reply(c, xcb_get_geometry(c, w), nullptr))
        {
            if (auto *t = xcb_translate_coordinates_reply(
                    c, xcb_translate_coordinates(c, w, root, 0, 0), nullptr))
            {
                rect = QRect(t->dst_x, t->dst_y, g->width + 2 * g->border_width,
                             g->height + 2 * g->border_width);
                std::free(t);
            }
            std::free(g);
        }
    xcb_disconnect(c);
    return rect;
}

// Full-screen overlay over a frozen screenshot: drag a rectangle, Enter or release
// to take it, Esc or right click to cancel.
class AreaPicker : public QWidget
{
  public:
    AreaPicker(const QPixmap &shot, const QRect &desktop) : QWidget(nullptr), shot(shot)
    {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                       Qt::BypassWindowManagerHint);
        setGeometry(desktop);
        setCursor(Qt::CrossCursor);
        setMouseTracking(true);
    }
    QRect result; // in widget coordinates; empty when cancelled
    bool done = false;

  protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.drawPixmap(0, 0, shot);
        p.fillRect(rect(), QColor(0, 0, 0, 110));
        const QRect sel = selection();
        if (!sel.isEmpty())
        {
            const qreal dpr = shot.devicePixelRatio();
            p.drawPixmap(QRectF(sel), shot, QRectF(sel.x()*dpr, sel.y()*dpr,
                                                  sel.width()*dpr, sel.height()*dpr));
            p.setPen(QPen(palette().color(QPalette::Highlight), 2));
            p.drawRect(sel.adjusted(0, 0, -1, -1));
            const QString size = QStringLiteral("%1 × %2").arg(sel.width()).arg(sel.height());
            const QRect label(sel.left(), std::max(0, sel.top() - 24),
                              fontMetrics().horizontalAdvance(size) + 12, 20);
            p.fillRect(label, QColor(0, 0, 0, 180));
            p.setPen(Qt::white);
            p.drawText(label, Qt::AlignCenter, size);
        }
        else
        {
            const QString hint = luvarek::ltr("Drag to select an area · Esc cancels");
            QFont f = font();
            f.setPointSizeF(f.pointSizeF() * 1.3);
            p.setFont(f);
            p.setPen(Qt::white);
            p.drawText(rect(), Qt::AlignCenter, hint);
        }
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::RightButton)
            return finish(false);
        start = end = e->position().toPoint();
        dragging = true;
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!dragging)
            return;
        end = e->position().toPoint();
        update();
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton || !dragging)
            return;
        end = e->position().toPoint();
        dragging = false;
        finish(selection().width() > 2 && selection().height() > 2);
    }
    void closeEvent(QCloseEvent *e) override
    {
        done = true;
        QWidget::closeEvent(e);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Escape)
            finish(false);
        else if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) &&
                 !selection().isEmpty())
            finish(true);
    }

  private:
    QRect selection() const
    {
        // From the press point to the release point, exclusive (a 200 px drag is 200 px).
        return QRect(QPoint(std::min(start.x(), end.x()), std::min(start.y(), end.y())),
                     QSize(std::abs(end.x() - start.x()), std::abs(end.y() - start.y())));
    }
    void finish(bool ok)
    {
        result = ok ? selection() : QRect();
        done = true;
        close();
    }
    QPixmap shot;
    QPoint start, end;
    bool dragging = false;
};

enum class CaptureMode { Full, Window, Area };

QPixmap capture(CaptureMode mode, bool &cancelled)
{
    cancelled = false;
    const QRect desktop = virtualDesktop();
    if (mode == CaptureMode::Window)
    {
        const QRect frame = activeWindowFrame().intersected(desktop);
        return grab(frame.isEmpty() ? desktop : frame);
    }
    if (mode != CaptureMode::Area)
        return grab(desktop);
    const QPixmap shot = grab(desktop);
    if (shot.isNull()) return {};
    AreaPicker picker(shot, desktop);
    picker.show();
    picker.activateWindow();
    picker.grabKeyboard();
    while (!picker.done)
        qApp->processEvents(QEventLoop::WaitForMoreEvents);
    cancelled = picker.result.isEmpty();
    // QRect from the overlay is logical pixels; QPixmap::copy uses device pixels.
    const qreal dpr = shot.devicePixelRatio();
    const QRect r = picker.result;
    return cancelled ? QPixmap() : shot.copy(QRect(qRound(r.x()*dpr), qRound(r.y()*dpr),
                                                   qRound(r.width()*dpr), qRound(r.height()*dpr)));
}

QString suggestedFile()
{
    const QString dir = luvarek::SessionSettings::read().screenshotDirectory();
    const QString base = dir + "/" + luvarek::ltr("Screenshot") + " " +
                         QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss");
    QString file = base + ".png";
    for (int n = 2; QFileInfo::exists(file); ++n)
        file = base + QStringLiteral("-%1.png").arg(n);
    return file;
}

// No separate capture process, no permanent screenshot daemon. The window owns
// only the latest capture and uses the same X11 engine as the keyboard shortcuts.
class ScreenshotWindow : public QWidget
{
  public:
    ScreenshotWindow()
    {
        setWindowTitle(QStringLiteral("Luvarek Studio"));
        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(12, 12, 12, 12);
        tabs = new QTabWidget(this);
        outer->addWidget(tabs);
        auto *capturePage = new QWidget(tabs);
        auto *captureScroll = new QScrollArea(tabs);
        captureScroll->setWidgetResizable(true);
        captureScroll->setFrameShape(QFrame::NoFrame);
        captureScroll->setWidget(capturePage);
        tabs->addTab(captureScroll, QIcon::fromTheme("camera-photo"), luvarek::ltr("Screenshot"));
        auto *layout = new QVBoxLayout(capturePage);
        layout->setContentsMargins(12, 12, 12, 12);
        layout->setSpacing(10);
        auto *form = new QFormLayout;
        mode = new QComboBox(this);
        mode->addItems({luvarek::ltr("Screenshot of the screen"),
                        luvarek::ltr("Screenshot of the window"),
                        luvarek::ltr("Screenshot of an area")});
        delay = new QSpinBox(this);
        delay->setRange(0, 60);
        delay->setSuffix(luvarek::ltr(" seconds"));
        form->addRow(luvarek::ltr("Capture mode"), mode);
        form->addRow(luvarek::ltr("Capture delay"), delay);
        layout->addLayout(form);
        auto *take = new QPushButton(QIcon::fromTheme("camera-photo"), luvarek::ltr("Take screenshot"), this);
        take->setDefault(true);
        layout->addWidget(take);
        preview = new QLabel(luvarek::ltr("No screenshot yet"), this);
        preview->setAlignment(Qt::AlignCenter);
        preview->setFrameShape(QFrame::StyledPanel);
        preview->setMinimumSize(220, 140);
        preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        layout->addWidget(preview, 1);
        status = new QLabel(this);
        status->setWordWrap(true);
        layout->addWidget(status);
        auto *actions = new QHBoxLayout;
        save = new QPushButton(QIcon::fromTheme("document-save"), luvarek::ltr("Save screenshot"), this);
        copy = new QPushButton(QIcon::fromTheme("edit-copy"), luvarek::ltr("Copy"), this);
        auto *folder = new QPushButton(QIcon::fromTheme("folder-open"), luvarek::ltr("Open folder"), this);
        auto *closeButton = new QPushButton(luvarek::ltr("Close"), this);
        actions->addWidget(save);
        actions->addWidget(copy);
        actions->addWidget(folder);
        actions->addStretch();
        actions->addWidget(closeButton);
        layout->addLayout(actions);
        save->setEnabled(false);
        copy->setEnabled(false);
        connect(take, &QPushButton::clicked, this, [this] { beginCapture(); });
        connect(save, &QPushButton::clicked, this, [this] { saveCapture(); });
        connect(copy, &QPushButton::clicked, this, [this] {
            if (image.isNull()) return;
            QApplication::clipboard()->setImage(image.toImage());
            status->setText(luvarek::ltr("Also copied to the clipboard."));
        });
        connect(folder, &QPushButton::clicked, this, [this] {
            const QString dir = lastFile.isEmpty() ? luvarek::SessionSettings::read().screenshotDirectory()
                                                   : QFileInfo(lastFile).absolutePath();
            if (!QDir().mkpath(dir) || !QDesktopServices::openUrl(QUrl::fromLocalFile(dir)))
                status->setText(luvarek::ltr("Could not open screenshot folder"));
        });
        connect(closeButton, &QPushButton::clicked, this, &QWidget::close);
        recorder = new RecorderPage(tabs);
        auto *recordScroll = new QScrollArea(tabs);
        recordScroll->setWidgetResizable(true);
        recordScroll->setFrameShape(QFrame::NoFrame);
        recordScroll->setWidget(recorder);
        recorderTab = recordScroll;
        tabs->addTab(recorderTab, QIcon::fromTheme("media-record"), luvarek::ltr("Screen recording"));
        narratorTab = new QWidget(tabs);
        narratorLayout = new QVBoxLayout(narratorTab);
        narratorLayout->setContentsMargins(0, 0, 0, 0);
        tabs->addTab(narratorTab, QIcon::fromTheme("luvarek-narrator"), luvarek::ltr("Narrator"));
        connect(tabs, &QTabWidget::currentChanged, this, [this](int) {
            if (tabs->currentWidget() == narratorTab) ensureNarrator();
            else if (narrator) narrator->pausePreview();
        });
        recorder->onNarrate = [this](const QString &path) {
            showNarrator();
            if (narrator) narrator->openRecording(path);
        };
        resize(800, 600);
        if (auto *screen = QGuiApplication::primaryScreen())
            resize(size().boundedTo(screen->availableGeometry().size() - QSize(24, 48)));
        if (auto *screen = QGuiApplication::primaryScreen())
            move(screen->availableGeometry().center() - rect().center());
    }

    void showRecorder() { tabs->setCurrentWidget(recorderTab); }
    void showNarrator() { tabs->setCurrentWidget(narratorTab); }
    void ensureNarrator(bool warn = true)
    {
        if (narrator) return;
        NarratorStudio::initialize();
        narrator = new MainWindow(narratorTab);
        narratorLayout->addWidget(narrator);
        narrator->show();
        if (warn) NarratorStudio::checkEdge(narrator);
    }

    bool studioSelfTest()
    {
        if (narrator || tabs->count() != 3) return false;
        ensureNarrator(false);
        showNarrator();
        resize(720, 480);
        QApplication::processEvents();
        return narrator && !narrator->isWindow() && narrator->isVisible() &&
               narrator->findChild<QComboBox *>("scriptLanguage") != nullptr && tabs->currentWidget() == narratorTab;
    }

    bool selfTest()
    {
        if (!recorder || !recorder->selfTest() || tabs->count() != 3 || narrator != nullptr) return false;
        if (mode->count() != 3 || delay->minimum() != 0 || delay->maximum() != 60 || save->isEnabled())
            return false;
        QPixmap sample(320, 200);
        sample.fill(Qt::green);
        setCapture(sample);
        QTemporaryDir tmp;
        const QString path = tmp.filePath("test.png");
        return tmp.isValid() && save->isEnabled() && copy->isEnabled() &&
               !preview->pixmap().isNull() && image.save(path, "PNG") && QPixmap(path).size() == sample.size();
    }

  protected:
    void resizeEvent(QResizeEvent *e) override
    {
        QWidget::resizeEvent(e);
        updatePreview();
    }
    void closeEvent(QCloseEvent *e) override
    {
        if (recorder && recorder->active()) {
            tabs->setCurrentWidget(recorderTab);
            e->ignore();
            recorder->preventClose();
            return;
        }
        if (narrator && !narrator->close()) { e->ignore(); return; }
        closing = true;
        // Preserve X11 clipboard ownership after closing only when needed.
        if (QApplication::clipboard()->ownsClipboard())
        {
            connect(QApplication::clipboard(), &QClipboard::dataChanged, this, [] {
                if (!QApplication::clipboard()->ownsClipboard()) qApp->quit();
            });
            QTimer::singleShot(5 * 60 * 1000, qApp, &QCoreApplication::quit);
        }
        else QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        QWidget::closeEvent(e);
    }

  private:
    void updatePreview()
    {
        if (!preview || image.isNull()) return;
        const QSize target = preview->contentsRect().size();
        if (target.isEmpty()) return;
        const qreal scale = preview->devicePixelRatioF();
        QPixmap scaled = image.scaled(target * scale, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(scale);
        preview->setPixmap(scaled);
    }
    void setCapture(const QPixmap &shot)
    {
        image = shot;
        lastFile.clear();
        save->setEnabled(!image.isNull());
        copy->setEnabled(!image.isNull());
        updatePreview();
        status->setText(QStringLiteral("%1 × %2 px").arg(image.width()).arg(image.height()));
    }
    void beginCapture()
    {
        if (busy || closing || (recorder && recorder->active())) return;
        busy = true;
        const auto captureMode = static_cast<CaptureMode>(mode->currentIndex());
        // Hiding first allows the WM to restore the previously active window.
        hide();
        QTimer::singleShot(std::max(350, delay->value()*1000), this, [this, captureMode] {
            if (closing) return;
            bool cancelled = false;
            const QPixmap shot = capture(captureMode, cancelled);
            if (!shot.isNull()) setCapture(shot);
            else if (cancelled) status->setText(luvarek::ltr("Capture cancelled"));
            else status->setText(luvarek::ltr("Could not capture the screen"));
            busy = false;
            show();
            raise();
            activateWindow();
        });
    }
    void saveCapture()
    {
        if (image.isNull()) return;
        const QString suggestion = lastFile.isEmpty() ? suggestedFile() : lastFile;
        QDir().mkpath(QFileInfo(suggestion).absolutePath());
        QFileDialog dialog(this, luvarek::ltr("Save screenshot"), QFileInfo(suggestion).absolutePath(),
                           QStringLiteral("PNG (*.png)"));
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setFileMode(QFileDialog::AnyFile);
        dialog.setDefaultSuffix("png");
        dialog.selectFile(QFileInfo(suggestion).fileName());
        if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty()) return;
        const QString path = dialog.selectedFiles().first();
        if (image.save(path, "PNG"))
        {
            lastFile = path;
            status->setText(luvarek::ltr("Screenshot saved") + ": " + path);
        }
        else status->setText(luvarek::ltr("Screenshot not saved") + ": " + path);
    }
    QTabWidget *tabs = nullptr;
    RecorderPage *recorder = nullptr;
    QWidget *recorderTab = nullptr, *narratorTab = nullptr;
    QVBoxLayout *narratorLayout = nullptr;
    MainWindow *narrator = nullptr;
    QComboBox *mode = nullptr;
    QSpinBox *delay = nullptr;
    QLabel *preview = nullptr, *status = nullptr;
    QPushButton *save = nullptr, *copy = nullptr;
    QPixmap image;
    QString lastFile;
    bool busy = false, closing = false;
};

uint notify(const QString &summary, const QString &body, const QStringList &actions)
{
    QDBusInterface n("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                     "org.freedesktop.Notifications");
    QDBusReply<uint> id =
        n.call("Notify", QStringLiteral("Luvarek"), uint(0), QStringLiteral("camera-photo"),
               summary, body, actions, QVariantMap{}, -1);
    return id.isValid() ? id.value() : 0;
}

class ActionListener : public QObject
{
    Q_OBJECT
  public:
    uint id = 0;
    QString file;
  public slots:
    void invoked(uint which, const QString &key)
    {
        if (which != id)
            return;
        if (key == "open")
            QDesktopServices::openUrl(QUrl::fromLocalFile(file));
        else if (key == "folder")
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file).absolutePath()));
    }
};
} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    luvarek::setupApplication();
    QApplication::setApplicationName("luvarek-screenshot");
    app.setQuitOnLastWindowClosed(false);
    QCommandLineParser cli;
    cli.addHelpOption();
    QCommandLineOption full("full", "Whole screen (Print)."),
        window("window", "Active window (Alt+Print)."),
        area("area", "Choose an area (Shift+Print)."),
        delay("delay", "Wait this many seconds first.", "seconds", "0"),
        output("output", "Save to this file instead of the screenshot folder.", "file"),
        gui("gui", "Open the screenshot window."),
        recordGui("record", "Open the screen recording tab."),
        narrateGui("narrate", "Open the narrator tab."),
        selfTest("self-test", "Test the screenshot window without capturing the screen."),
        studioTest("studio-self-test", "Test the lazy embedded narrator without voice engines.");
    cli.addOptions({full, window, area, delay, output, gui, recordGui, narrateGui, selfTest, studioTest});
    cli.process(app);
    if (cli.isSet(gui) || cli.isSet(recordGui) || cli.isSet(narrateGui) || cli.isSet(selfTest) || cli.isSet(studioTest) || argc == 1)
    {
        luvarek::installAppearance(app);
        app.setWindowIcon(QIcon::fromTheme("luvarek-narrator", QIcon::fromTheme("accessories-screenshot", QIcon::fromTheme("camera-photo"))));
        ScreenshotWindow ui;
        if (cli.isSet(recordGui)) ui.showRecorder();
        if (cli.isSet(narrateGui)) ui.showNarrator();
        ui.show();
        if (cli.isSet(studioTest)) { app.processEvents(); return ui.studioSelfTest() ? 0 : 1; }
        if (cli.isSet(selfTest))
        {
            app.processEvents();
            return ui.selfTest() ? 0 : 1;
        }
        return app.exec();
    }
    const int wait = std::clamp(cli.value(delay).toInt(), 0, 60);
    // Let the key release and any menu close before taking the picture.
    QThread::msleep(wait > 0 ? wait * 1000 : 150);

    bool cancelled = false;
    const QPixmap image = capture(cli.isSet(window) ? CaptureMode::Window :
                                  cli.isSet(area) ? CaptureMode::Area : CaptureMode::Full, cancelled);
    if (cancelled) return 0;
    if (image.isNull())
    {
        std::cerr << "luvarek-screenshot: could not capture the screen\n";
        return 1;
    }

    QString file = cli.value(output);
    if (file.isEmpty())
    {
        file = suggestedFile();
        QDir().mkpath(QFileInfo(file).absolutePath());
    }
    if (!image.save(file, "PNG"))
    {
        std::cerr << "luvarek-screenshot: cannot write " << file.toStdString() << "\n";
        notify(luvarek::ltr("Screenshot not saved"), file, {});
        return 1;
    }
    std::cout << file.toStdString() << "\n";
    if (cli.isSet(output))
        return 0;

    // The image stays on the clipboard while this process owns it (X11): wait until
    // another program takes the clipboard, or five minutes.
    QApplication::clipboard()->setImage(image.toImage());
    ActionListener listener;
    listener.file = file;
    listener.id = notify(
        luvarek::ltr("Screenshot saved"),
        QFileInfo(file).fileName() + "\n" +
            luvarek::ltr("Also copied to the clipboard."),
        {"open", luvarek::ltr("Open"), "folder", luvarek::ltr("Open folder")});
    QDBusConnection::sessionBus().connect(
        "org.freedesktop.Notifications", "/org/freedesktop/Notifications",
        "org.freedesktop.Notifications", "ActionInvoked", &listener, SLOT(invoked(uint, QString)));
    QObject::connect(QApplication::clipboard(), &QClipboard::dataChanged, &app,
                     []
                     {
                         if (!QApplication::clipboard()->ownsClipboard())
                             QTimer::singleShot(30000, qApp, &QCoreApplication::quit);
                     });
    QTimer::singleShot(5 * 60 * 1000, &app, &QCoreApplication::quit);
    return app.exec();
}

#include "main.moc"
