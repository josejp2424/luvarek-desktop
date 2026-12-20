// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-settingsd (dev26): screen lock, idle suspend, screensaver inhibition and
// keyboard layouts for a Luvarek session. Since 0.1.6-dev9 started and supervised by
// luvarek-session (before: XDG autostart, which users could switch off in Config).
//
//   luvarek-settingsd               the daemon (one per session, D-Bus name
//                                   org.luvarek.SettingsDaemon)
//   luvarek-settingsd --lock        lock now (Super+L); works without the daemon too
//   luvarek-settingsd --run-locker  run the configured locker in the foreground
//                                   (what xss-lock starts)
//
// Locking is done by a proven locker (xsecurelock, i3lock or slock), driven by
// xss-lock when it is installed: xss-lock locks on the X screensaver timeout and
// before suspend (logind/elogind PrepareForSleep). Luvarek does not draw its own
// lock screen.
#include "colorschemes.hpp"
#include "display.hpp"
#include "globaltheme.hpp"
#include "sessionsettings.hpp"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QFileSystemWatcher>
#include <QHash>
#include <QTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTimer>
#include <cstdlib>
#include <iostream>
#include <unistd.h>
#include <xcb/screensaver.h>
#include <xcb/xcb.h>

namespace
{
const char *kService = "org.luvarek.SettingsDaemon";
const char *kPath = "/org/luvarek/SettingsDaemon";

QString windowColor()
{
    QSettings desktop(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) +
                          "/luvarek/desktop.conf",
                      QSettings::IniFormat);
    auto key = desktop.value("Appearance/Theme", "steel-green").toString();
    const auto *scheme = luvarek::colorScheme(key);
    return (scheme ? scheme->window : QColor("#1b202c")).name().mid(1);
}

// The locker command as program + arguments; empty when none is installed.
QStringList lockerCommand(const luvarek::SessionSettings &s)
{
    if (s.locker != "auto")
        return QProcess::splitCommand(s.locker);
    if (!QStandardPaths::findExecutable("xsecurelock").isEmpty())
        return {"xsecurelock"};
    if (!QStandardPaths::findExecutable("i3lock").isEmpty())
        return {"i3lock", "--nofork", "--show-failed-attempts", "--color", windowColor()};
    if (!QStandardPaths::findExecutable("slock").isEmpty())
        return {"slock"};
    return {};
}

int runLocker()
{
    const auto cmd = lockerCommand(luvarek::SessionSettings::read());
    if (cmd.isEmpty())
    {
        std::cerr
            << "luvarek-settingsd: no screen locker installed (xsecurelock, i3lock or slock)\n";
        return 1;
    }
    std::vector<QByteArray> storage;
    std::vector<char *> argv;
    for (const auto &a : cmd)
        storage.push_back(a.toLocal8Bit());
    for (auto &a : storage)
        argv.push_back(a.data());
    argv.push_back(nullptr);
    execvp(argv[0], argv.data()); // keeps xss-lock's file descriptors
    std::cerr << "luvarek-settingsd: cannot run " << argv[0] << "\n";
    return 1;
}

class Daemon : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.luvarek.SettingsDaemon")
  public:
    explicit Daemon(xcb_connection_t *c) : x(c)
    {
        screen = xcb_setup_roots_iterator(xcb_get_setup(x)).data;
        const auto *ext = xcb_get_extension_data(x, &xcb_screensaver_id);
        haveScreensaverExt = ext && ext->present;
        // Editors and QSettings write in several steps (truncate, write, rename): read
        // the file once it has been quiet for a moment.
        settle.setSingleShot(true);
        settle.setInterval(300);
        connect(&settle, &QTimer::timeout, this, &Daemon::reload);
        connect(&watcher, &QFileSystemWatcher::fileChanged, &settle, qOverload<>(&QTimer::start));
        connect(&watcher, &QFileSystemWatcher::directoryChanged, &settle,
                qOverload<>(&QTimer::start));
        idle.setInterval(20000);
        connect(&idle, &QTimer::timeout, this, &Daemon::checkIdle);
        idle.start();
        connect(&xssLock, &QProcess::finished, this,
                [this]
                {
                    if (!quitting && xssWanted)
                        QTimer::singleShot(5000, this, &Daemon::startXssLock);
                });
        reload();
    }
    ~Daemon() override
    {
        quitting = true;
        if (xssLock.state() != QProcess::NotRunning)
        {
            xssLock.terminate();
            xssLock.waitForFinished(1000);
        }
    }

  public slots:
    void Lock()
    {
        // With xss-lock: activate the X screensaver, xss-lock runs the locker (and
        // knows it is locked). Without it: run the locker ourselves.
        if (xssLock.state() == QProcess::Running)
        {
            xcb_force_screen_saver(x, XCB_SCREEN_SAVER_ACTIVE);
            xcb_flush(x);
            return;
        }
        if (locker.state() != QProcess::NotRunning)
            return;
        locker.start(QCoreApplication::applicationFilePath(), {"--run-locker"});
    }
    void Reload()
    {
        reload();
    }
    QString Status() const
    {
        return QStringLiteral("locker=%1 xss-lock=%2 inhibitors=%3 layouts=%4")
            .arg(lockerCommand(settings).value(0, "none"))
            .arg(xssLock.state() == QProcess::Running ? "running" : "off")
            .arg(inhibitors.size())
            .arg(settings.layouts.join(','));
    }

  public:
    // org.freedesktop.ScreenSaver: video players and browsers keep the screen on.
    uint inhibit(const QString &sender)
    {
        const uint cookie = ++nextCookie;
        inhibitors.insert(cookie, sender);
        if (!senders)
        {
            senders = new QDBusServiceWatcher(this);
            senders->setConnection(QDBusConnection::sessionBus());
            senders->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
            connect(senders, &QDBusServiceWatcher::serviceUnregistered, this,
                    [this](const QString &gone)
                    {
                        for (auto it = inhibitors.begin(); it != inhibitors.end();)
                            it = it.value() == gone ? inhibitors.erase(it) : std::next(it);
                        senders->removeWatchedService(gone);
                        updateSuspendState();
                    });
        }
        senders->addWatchedService(sender);
        updateSuspendState();
        return cookie;
    }
    void unInhibit(uint cookie)
    {
        inhibitors.remove(cookie);
        updateSuspendState();
    }
    void simulateActivity()
    {
        xcb_force_screen_saver(x, XCB_SCREEN_SAVER_RESET);
        xcb_flush(x);
    }

  private:
    void reload()
    {
        // QSettings replaces the file, which drops it from the watcher: watch again.
        const QString file = luvarek::SessionSettings::path();
        QDir().mkpath(QFileInfo(file).absolutePath());
        if (!watcher.directories().contains(QFileInfo(file).absolutePath()))
            watcher.addPath(QFileInfo(file).absolutePath());
        if (QFileInfo::exists(file) && !watcher.files().contains(file))
            watcher.addPath(file);
        const auto next = luvarek::SessionSettings::read();
        if (qEnvironmentVariableIsSet("LUVAREK_SETTINGSD_DEBUG"))
            std::cerr << "luvarek-settingsd: reload, layouts="
                      << next.layouts.join(',').toStdString() << "\n";
        const bool first = !loaded;
        loaded = true;
        const bool lockChanged =
            first || next.lock != settings.lock || next.lockMinutes != settings.lockMinutes ||
            next.lockOnSuspend != settings.lockOnSuspend || next.locker != settings.locker;
        const bool keyboardChanged =
            first || next.layouts != settings.layouts || next.layoutSwitch != settings.layoutSwitch;
        settings = next;
        if (lockChanged)
            applyLock();
        if (keyboardChanged)
            applyKeyboard();
    }
    void applyLock()
    {
        // X screensaver timeout = lock delay. Left alone when locking is off, so the
        // X server's own blanking keeps working as configured elsewhere.
        if (settings.lock)
        {
            xcb_set_screen_saver(x, int16_t(std::min(settings.lockMinutes * 60, 32767)), 0,
                                 XCB_BLANKING_PREFERRED, XCB_EXPOSURES_ALLOWED);
            xcb_flush(x);
        }
        xssWanted = (settings.lock || settings.lockOnSuspend) &&
                    !lockerCommand(settings).isEmpty() &&
                    !QStandardPaths::findExecutable("xss-lock").isEmpty();
        if (xssLock.state() != QProcess::NotRunning)
        {
            quitting = true;
            xssLock.terminate();
            xssLock.waitForFinished(1000);
            quitting = false;
        }
        if (xssWanted)
            startXssLock();
        else if (lockerCommand(settings).isEmpty())
            std::cerr
                << "luvarek-settingsd: no screen locker installed; the screen will not be locked\n";
        else if (QStandardPaths::findExecutable("xss-lock").isEmpty())
            std::cerr << "luvarek-settingsd: xss-lock is not installed; locking on idle only, not "
                         "before suspend\n";
    }
    void startXssLock()
    {
        if (!xssWanted || xssLock.state() != QProcess::NotRunning)
            return;
        // --ignore-sleep when the user does not want a lock before suspend.
        QStringList args;
        if (!settings.lockOnSuspend)
            args << "--ignore-sleep";
        args << "--" << QCoreApplication::applicationFilePath() << "--run-locker";
        xssLock.setProcessChannelMode(QProcess::ForwardedChannels);
        xssLock.start(QStandardPaths::findExecutable("xss-lock"), args);
    }
    void applyKeyboard()
    {
        if (settings.layouts.isEmpty())
            return; // the system's (or the user's own) keyboard configuration stays
        QStringList args{"-layout", settings.layouts.join(','), "-option", ""};
        if (!settings.layoutSwitch.isEmpty() && settings.layouts.size() > 1)
            args << "-option" << settings.layoutSwitch;
        const int code = QProcess::execute("setxkbmap", args);
        if (code != 0)
            std::cerr << "luvarek-settingsd: setxkbmap " << args.join(' ').toStdString()
                      << " failed\n";
    }
    void updateSuspendState()
    {
        if (haveScreensaverExt)
        {
            xcb_screensaver_suspend(x, inhibitors.isEmpty() ? 0 : 1);
            xcb_flush(x);
        }
    }
    bool onBattery() const
    {
        QDBusInterface upower("org.freedesktop.UPower", "/org/freedesktop/UPower",
                              "org.freedesktop.UPower", QDBusConnection::systemBus());
        return upower.isValid() && upower.property("OnBattery").toBool();
    }
    void checkIdle()
    {
        if (!haveScreensaverExt)
            return;
        auto *info = xcb_screensaver_query_info_reply(
            x, xcb_screensaver_query_info(x, screen->root), nullptr);
        if (!info)
            return;
        const quint64 idleMs = info->ms_since_user_input;
        std::free(info);
        if (idleMs < 60000)
        {
            suspendedThisIdle = false;
            return;
        }
        // Without xss-lock nothing locks on the screensaver timeout: do it here.
        if (settings.lock && xssLock.state() != QProcess::Running && inhibitors.isEmpty() &&
            idleMs >= quint64(settings.lockMinutes) * 60000 &&
            locker.state() == QProcess::NotRunning && !lockedThisIdle)
        {
            lockedThisIdle = true;
            Lock();
        }
        if (idleMs < quint64(settings.lockMinutes) * 60000)
            lockedThisIdle = false;
        const int minutes = onBattery() ? settings.suspendOnBattery : settings.suspendOnAC;
        if (minutes <= 0 || !inhibitors.isEmpty() || suspendedThisIdle ||
            idleMs < quint64(minutes) * 60000)
            return;
        QDBusInterface login("org.freedesktop.login1", "/org/freedesktop/login1",
                             "org.freedesktop.login1.Manager", QDBusConnection::systemBus());
        QDBusReply<QString> can = login.call("CanSuspend");
        if (!can.isValid() || (can.value() != "yes" && can.value() != "challenge"))
            return;
        suspendedThisIdle = true;
        std::cerr << "luvarek-settingsd: idle for " << idleMs / 60000 << " min, suspending\n";
        login.asyncCall("Suspend", false);
    }

    xcb_connection_t *x;
    xcb_screen_t *screen = nullptr;
    bool haveScreensaverExt = false, loaded = false, quitting = false, xssWanted = false;
    bool suspendedThisIdle = false, lockedThisIdle = false;
    luvarek::SessionSettings settings;
    QFileSystemWatcher watcher;
    QProcess xssLock, locker;
    QTimer idle, settle;
    QHash<uint, QString> inhibitors;
    uint nextCookie = 0;
    QDBusServiceWatcher *senders = nullptr;
};

// org.freedesktop.ScreenSaver, at /org/freedesktop/ScreenSaver and /ScreenSaver.
class ScreenSaver : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")
  public:
    explicit ScreenSaver(Daemon &d) : daemon(d) {}
  public slots:
    uint Inhibit(const QString &application, const QString &reason)
    {
        std::cerr << "luvarek-settingsd: " << application.toStdString() << " keeps the screen on ("
                  << reason.toStdString() << ")\n";
        return daemon.inhibit(calledFromDBus() ? message().service() : QString());
    }
    void UnInhibit(uint cookie)
    {
        daemon.unInhibit(cookie);
    }
    void SimulateUserActivity()
    {
        daemon.simulateActivity();
    }
    bool GetActive()
    {
        return false;
    }

  private:
    Daemon &daemon;
};
} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("luvarek-settingsd");
    const auto args = app.arguments();
    if (args.contains("--run-locker"))
        return runLocker();
    auto bus = QDBusConnection::sessionBus();
    if (args.contains("--lock"))
    {
        if (bus.isConnected() && bus.interface()->isServiceRegistered(kService))
        {
            QDBusInterface(kService, kPath, "org.luvarek.SettingsDaemon", bus).call("Lock");
            return 0;
        }
        return runLocker();
    }
        if (const int i = args.indexOf("--night-light"); i >= 0)
    {
        // dev29: set a colour temperature once (6500 = neutral), or print what the
        // daemon would use now.
        if (i + 1 < args.size() && args[i + 1] != "status")
        {
            QString error;
            const bool ok = luvarek::display::setTemperature(args[i + 1].toInt(), &error);
            if (!ok)
                std::cerr << "luvarek-settingsd: " << error.toStdString() << "\n";
            return ok ? 0 : 1;
        }
        std::cout << luvarek::display::nightTemperature(luvarek::display::NightLight::read(), QTime::currentTime())
                  << "\n";
        return 0;
    }
    if (args.contains("--list-displays"))
    {
        // dev28: the screens as Luvarek sees them, and the key of their profile.
        QString error;
        const auto screens = luvarek::display::query(&error);
        const QJsonObject out{{"key", luvarek::display::profileKey(screens)},
                              {"outputs", luvarek::display::toJson(screens)}};
        std::cout << QJsonDocument(out).toJson().toStdString();
        if (!error.isEmpty())
            std::cerr << "luvarek-settingsd: " << error.toStdString() << "\n";
        return screens.isEmpty() ? 1 : 0;
    }
    if (args.contains("--apply-displays"))
    {
        // dev28: what the daemon does when screens come and go, once (for tests and scripts).
        QString error;
        const auto what = luvarek::display::applyForCurrent(&error);
        std::cout << (what.isEmpty() ? std::string("nothing to change") : what.toStdString())
                  << "\n";
        if (!error.isEmpty())
            std::cerr << "luvarek-settingsd: " << error.toStdString() << "\n";
        return error.isEmpty() ? 0 : 1;
    }
        if (args.contains("--default-theme"))
    {
        // dev32: what the daemon does at login for the default theme, once (tests, scripts).
        QString error;
        const QString what = luvarek::applyDefaultGlobalThemeOnce(&error);
        std::cout << (what.isEmpty() ? std::string("not applied") : what.toStdString()) << "\n";
        if (!error.isEmpty())
            std::cerr << "luvarek-settingsd: " << error.toStdString() << "\n";
        return what.isEmpty() ? 1 : 0;
    }
    if (args.contains("--status"))
    {
        QDBusReply<QString> r =
            QDBusInterface(kService, kPath, "org.luvarek.SettingsDaemon", bus).call("Status");
        std::cout << (r.isValid() ? r.value().toStdString() : "not running") << "\n";
        return r.isValid() ? 0 : 1;
    }
    if (!bus.isConnected() || !bus.registerService(kService))
    {
        std::cerr << "luvarek-settingsd: already running or no session bus\n";
        return 2; // 0.1.6-dev9: the session supervisor does not restart it
    }
    int screenNumber = 0;
    xcb_connection_t *x = xcb_connect(nullptr, &screenNumber);
    if (!x || xcb_connection_has_error(x))
    {
        std::cerr << "luvarek-settingsd: cannot connect to the X server\n";
        return 1;
    }
        // 0.1.1: The official Luvarek theme for a user who has never chosen an appearance (once; see globaltheme.hpp).
    // The panel, menu, window manager and Qt/GTK programs follow the change while running.
    {
        QString error;
        const QString what = luvarek::applyDefaultGlobalThemeOnce(&error);
        if (what.startsWith("applied"))
            std::cerr << "luvarek-settingsd: default theme: " << what.toStdString() << "\n";
        if (!error.isEmpty())
            std::cerr << "luvarek-settingsd: default theme: " << error.toStdString() << "\n";
    }
    Daemon daemon(x);
    bus.registerObject(kPath, &daemon, QDBusConnection::ExportAllSlots);
    ScreenSaver saver(daemon);
    if (bus.registerService("org.freedesktop.ScreenSaver"))
    {
        bus.registerObject("/org/freedesktop/ScreenSaver", &saver, QDBusConnection::ExportAllSlots);
        bus.registerObject("/ScreenSaver", &saver, QDBusConnection::ExportAllSlots);
    }
    else
        std::cerr << "luvarek-settingsd: another program provides org.freedesktop.ScreenSaver\n";
    // dev28: screens. At login and whenever a monitor is connected or disconnected, the
    // saved profile for that set of monitors, or the new-screen policy. Changes of mode or
    // position made while the same monitors stay connected (Config) are left alone.
    namespace display = luvarek::display;
    display::Watcher screens;
    QString lastKey = display::profileKey(display::query());
    auto applyScreens = []
    {
        QString error;
        const auto what = display::applyForCurrent(&error);
        if (!what.isEmpty())
            std::cerr << "luvarek-settingsd: screens: " << what.toStdString() << "\n";
        if (!error.isEmpty())
            std::cerr << "luvarek-settingsd: screens: " << error.toStdString() << "\n";
    };
    applyScreens();
    QObject::connect(&screens, &display::Watcher::screensChanged, &app,
                     [&]
                     {
                         const QString key = display::profileKey(display::query());
                         if (key == lastKey)
                             return;
                         lastKey = key;
                         applyScreens();
                     });
    {
        // The scale only when it was chosen in Config: never undo an Xft.dpi of ~/.Xresources.
        QSettings desktop(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) +
                              "/luvarek/desktop.conf",
                          QSettings::IniFormat);
        if (desktop.contains("Display/Scale"))
            display::applyScale(display::scalePercent());
    }
        // dev29: night light. Only touches the colours once it has changed them: a gamma set
    // by another program is left alone while night light is off.
    int appliedKelvin = -1;
    auto applyNight = [&appliedKelvin]
    {
        const int k = display::nightTemperature(display::NightLight::read(), QTime::currentTime());
        if (k == appliedKelvin || (appliedKelvin < 0 && k == 6500))
            return;
        if (std::abs(k - appliedKelvin) < 15 && k != 6500)
            return;
        QString error;
        if (display::setTemperature(k, &error))
            appliedKelvin = k;
        else
            std::cerr << "luvarek-settingsd: night light: " << error.toStdString() << "\n";
    };
    QTimer nightTimer;
    nightTimer.setInterval(10000); // smooth enough for the fades
    QObject::connect(&nightTimer, &QTimer::timeout, &app, applyNight);
    nightTimer.start();
    QFileSystemWatcher nightConfig;
    const QString configDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/luvarek";
    nightConfig.addPath(configDir);
    QTimer nightDebounce;
    nightDebounce.setSingleShot(true);
    nightDebounce.setInterval(300);
    QObject::connect(&nightConfig, &QFileSystemWatcher::directoryChanged, &nightDebounce,
                     qOverload<>(&QTimer::start));
    QObject::connect(&nightDebounce, &QTimer::timeout, &app, applyNight);
    // A new monitor gets the current colours too.
    QObject::connect(&screens, &display::Watcher::screensChanged, &app,
                     [&]
                     {
                         const int k = appliedKelvin;
                         appliedKelvin = k < 0 ? -1 : 0; // force
                         applyNight();
                     });
    applyNight();
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [&appliedKelvin] {
        if (appliedKelvin >= 0 && appliedKelvin != 6500)
            display::setTemperature(6500);
    });
    // 0.1.4-41: settingsd is started by D-Bus activation, not by the session, so nothing stops
    // it when the X server goes away (crash, killed X, a session bus left by dbus-launch). It
    // used to stay alive forever, one more per login. Watch the connection and leave with it.
    QSocketNotifier xWatch(xcb_get_file_descriptor(x), QSocketNotifier::Read);
    QObject::connect(&xWatch, &QSocketNotifier::activated, &app, [x, &xWatch] {
        while (auto *event = xcb_poll_for_event(x)) std::free(event); // nothing else reads this connection
        if (xcb_connection_has_error(x)) {
            xWatch.setEnabled(false);
            std::cerr << "luvarek-settingsd: X server connection lost; exiting\n";
            QCoreApplication::exit(0);
        }
    });
    const int code = app.exec();
    xcb_disconnect(x);
    return code;
}

#include "main.moc"
