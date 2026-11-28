// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-screenshot (dev26): Print = whole screen, Alt+Print = active window,
// Shift+Print = area. Saves a PNG in Pictures/Screenshots (or the folder chosen in
// Config), copies it to the clipboard and says so in a notification.
#include "sessionsettings.hpp"
#include "../core/i18n.hpp"
#include <QApplication>
#include <QClipboard>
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
    return QGuiApplication::primaryScreen()->grabWindow(0, area.x(), area.y(), area.width(),
                                                        area.height());
}

// The active window's frame (with its title bar) in root coordinates.
QRect activeWindowFrame()
{
    xcb_connection_t *c = xcb_connect(nullptr, nullptr);
    if (!c || xcb_connection_has_error(c))
        return {};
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
            p.drawPixmap(sel, shot, sel);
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
    luvarek::installTranslations(); // dev36
    QApplication::setApplicationName("luvarek-screenshot");
    QCommandLineParser cli;
    cli.addHelpOption();
    QCommandLineOption full("full", "Whole screen (Print)."),
        window("window", "Active window (Alt+Print)."),
        area("area", "Choose an area (Shift+Print)."),
        delay("delay", "Wait this many seconds first.", "seconds", "0"),
        output("output", "Save to this file instead of the screenshot folder.", "file");
    cli.addOptions({full, window, area, delay, output});
    cli.process(app);
    const int wait = std::clamp(cli.value(delay).toInt(), 0, 60);
    // Let the key release and any menu close before taking the picture.
    QThread::msleep(wait > 0 ? wait * 1000 : 150);

    const QRect desktop = virtualDesktop();
    QPixmap image;
    if (cli.isSet(window))
    {
        const QRect frame = activeWindowFrame().intersected(desktop);
        image = grab(frame.isEmpty() ? desktop : frame);
    }
    else if (cli.isSet(area))
    {
        const QPixmap shot = grab(desktop);
        AreaPicker picker(shot, desktop);
        picker.show();
        picker.activateWindow();
        picker.grabKeyboard();
        while (!picker.done)
            app.processEvents(QEventLoop::WaitForMoreEvents);
        if (picker.result.isEmpty())
            return 0;
        image = shot.copy(picker.result);
    }
    else
        image = grab(desktop);
    if (image.isNull())
    {
        std::cerr << "luvarek-screenshot: could not capture the screen\n";
        return 1;
    }

    QString file = cli.value(output);
    if (file.isEmpty())
    {
        const QString dir = luvarek::SessionSettings::read().screenshotDirectory();
        QDir().mkpath(dir);
        file = dir + "/" + luvarek::ltr("Screenshot") + " " +
               QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss") + ".png";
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
