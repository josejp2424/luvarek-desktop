// SPDX-License-Identifier: GPL-3.0-or-later
#include "core.hpp"
#include "gtkintegration.hpp"
#include <QProcessEnvironment>
#include <QJsonDocument>
#include "panelsettings.hpp"
#include <QFileSystemWatcher>
#include <QSaveFile>
#include <QFile>
#include <unistd.h>
#include <signal.h>
#include <xcb/xcb.h>
#include <cstdlib>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <csignal>
#include <iostream>
#include <utility>

namespace {
volatile std::sig_atomic_t stopping = 0;
void signalHandler(int) { stopping = 1; }

void stop(QProcess &process)
{
    if (process.state() == QProcess::NotRunning) return;
    process.terminate();
    if (!process.waitForFinished(1800)) {
        process.kill();
        process.waitForFinished(1000);
    }
}

void setupTheme()
{
    QSettings settings(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                       + "/luvarek/desktop.conf", QSettings::IniFormat);
    const auto pref=luvarek::GtkPreferences::read();
    // Persist recovered selections without altering unrelated desktop preferences.
    if(pref.migrated){
        settings.setValue("Appearance/IconTheme",pref.icons);
        settings.setValue("Appearance/GtkTheme",pref.theme);
        if(pref.sync){QString error;if(!pref.write(&error))std::cerr<<"Cannot migrate GTK settings: "<<error.toStdString()<<"\n";}
    }
    const auto savedTheme=settings.value("Appearance/Theme","steel-green").toString();
    if(savedTheme!="steel-green"&&savedTheme!="outline"&&savedTheme!="gtk3"&&!savedTheme.startsWith("external:"))settings.setValue("Appearance/Theme","outline");
    settings.sync();
    if(!pref.cursor.isEmpty())qputenv("XCURSOR_THEME",pref.cursor.toUtf8());
    qputenv("XCURSOR_SIZE",QByteArray::number(pref.cursorSize));
    const auto theme=settings.value("Appearance/Theme","steel-green").toString();
    const bool external=theme.startsWith("external:");
    if(theme!="steel-green"&&theme!="outline"&&theme!="gtk3"&&!external)return;
    const auto plugins=QDir(QCoreApplication::applicationDirPath()+"/../lib/luvarek/qt6-plugins").absolutePath();
    if(QDir(plugins+"/styles").exists()){
        const auto old=qgetenv("QT_PLUGIN_PATH");
        qputenv("QT_PLUGIN_PATH",plugins.toUtf8()+(old.isEmpty()?QByteArray():QByteArray(":")+old));
        qputenv("QT_STYLE_OVERRIDE",external?"Luvarek-External":theme=="gtk3"?"Luvarek-Gtk":theme=="outline"?"Luvarek-Outline":"Luvarek-Steel-Green");
    }
    qputenv("ROX_QT_KEEP_PLATFORMTHEME","1");
    if(theme=="gtk3"){
        qputenv("LUVAREK_GTK_PALETTE",QByteArray());
        // Only one isolated GTK probe per login. The chosen GTK theme is not forced on other apps.
        QProcess probe;auto env=QProcessEnvironment::systemEnvironment();env.insert("GTK_THEME",pref.theme);probe.setProcessEnvironment(env);
        probe.start(luvarek::sibling("luvarek-gtk-palette"),QStringList{});
        if(probe.waitForFinished(3000)&&probe.exitStatus()==QProcess::NormalExit&&probe.exitCode()==0){
            auto result=probe.readAllStandardOutput().trimmed();if(QJsonDocument::fromJson(result).isObject())qputenv("LUVAREK_GTK_PALETTE",result);
        }else{probe.kill();probe.waitForFinished(1000);std::cerr<<"GTK palette unavailable; using native fallback\n";}
        qputenv("QT_QPA_PLATFORMTHEME",luvarek::gtkPlatformAvailable()?QByteArray("gtk3"):QByteArray());
    }

}

void updateBusEnvironment()
{
    const auto executable = QStandardPaths::findExecutable("dbus-update-activation-environment");
    if (executable.isEmpty()) { std::cerr << "D-Bus activation environment helper missing\n"; return; }
    QStringList names;
    for (const auto *name : {"DISPLAY", "XAUTHORITY", "XDG_CURRENT_DESKTOP", "XDG_SESSION_DESKTOP",
                             "DESKTOP_SESSION", "XDG_SESSION_TYPE", "QT_QPA_PLATFORM", "QT_PLUGIN_PATH",
                             "QT_STYLE_OVERRIDE", "QT_QPA_PLATFORMTHEME", "LUVAREK_GTK_PALETTE", "XCURSOR_SIZE", "XCURSOR_THEME", "ROX_QT_KEEP_PLATFORMTHEME", "LUVAREK_SESSION_SOCKET", "LUVAREK_MENU_SOCKET"}) {
        if (qEnvironmentVariableIsSet(name)) names << QString::fromLatin1(name);
    }
    QProcess update;
    update.setProcessChannelMode(QProcess::ForwardedChannels);
    update.start(executable, names);
    if (!update.waitForFinished(3000)) { update.kill(); update.waitForFinished(1000); }
    if (update.exitStatus() != QProcess::NormalExit || update.exitCode() != 0 ||
        update.error() == QProcess::FailedToStart) std::cerr << "D-Bus environment update failed\n";
}

// Fluxbox2-style ownership: only Picom for this UID and exact DISPLAY.
// Never signal an unrelated compositor or another X server.
void stopPreviousPicom()
{
    const auto display = qgetenv("DISPLAY");
    if (display.isEmpty()) return;
    for (const auto &id : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false;
        const int pid = id.toInt(&ok);
        if (!ok || pid <= 1) continue;
        const auto path = QStringLiteral("/proc/") + id;
        if (QFileInfo(path).ownerId() != uint(getuid())) continue;
        QFile comm(path + "/comm"), env(path + "/environ");
        if (!comm.open(QIODevice::ReadOnly) || comm.readAll().trimmed() != "picom" ||
            !env.open(QIODevice::ReadOnly)) continue;
        if (env.readAll().split('\0').contains(QByteArray("DISPLAY=") + display))
            ::kill(pid, SIGTERM);
    }
}

class Service final {
public:
    QProcess process;
    QTimer retry;
    QElapsedTimer uptime;
    QString name, executable;
    QStringList arguments;
    int failures = 0;
    bool enabled = false;
    bool scheduled = false;
    explicit Service(QString label) : name(std::move(label)) {
        retry.setSingleShot(true);
        process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    }
    void start() {
        if (!enabled || process.state() != QProcess::NotRunning) return;
        scheduled = false;
        uptime.start();
        process.start(executable, arguments);
    }
};
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    luvarek::setupApplication();
    if (qEnvironmentVariableIsEmpty("DISPLAY")) { std::cerr << "Luvarek requires X11 DISPLAY\n"; return 1; }
    setupTheme();
    // A private socket per session: no global pkill and no interference with other displays.
    QTemporaryDir socketDir(QDir::tempPath() + "/luvarek-session-XXXXXX");
    QLocalServer logout;
    logout.setSocketOptions(QLocalServer::UserAccessOption);
    if (socketDir.isValid() && logout.listen(socketDir.path() + "/logout")) {
        qputenv("LUVAREK_SESSION_SOCKET", logout.fullServerName().toUtf8());
        qputenv("LUVAREK_MENU_SOCKET", (socketDir.path()+"/menu").toUtf8());
        QObject::connect(&logout, &QLocalServer::newConnection, &app, [&] {
            while (auto *client = logout.nextPendingConnection()) { client->disconnectFromServer(); client->deleteLater(); }
            app.quit();
        });
    } else { qunsetenv("LUVAREK_SESSION_SOCKET"); qunsetenv("LUVAREK_MENU_SOCKET"); std::cerr << "Session logout socket unavailable\n"; }

    Service wm("Window manager"), rox("ROX desktop"), panel("Panel"),
            notifications("Notifications"), polkit("Polkit"), menu("Menu"), widgets("Widgets"), picom("Picom"), xsettings("XSETTINGS");
    wm.executable = luvarek::sibling("luvarek-wm");
    rox.executable = luvarek::roxExecutable(); rox.arguments = {"--desktop"};
    panel.executable = luvarek::sibling("luvarek-panel");
    menu.executable = luvarek::sibling("luvarek-menu"); menu.arguments = {"--service"};
    notifications.executable = luvarek::sibling("luvarek-notifications");
    polkit.executable = luvarek::sibling("luvarek-polkit");
    widgets.executable=luvarek::sibling("luvarek-widgets");picom.executable=QStandardPaths::findExecutable("picom");
    bool quitting = false, ready = false, initialReady = false, autostartDone = false;
    QByteArray wmOutput, panelOutput;
    QTimer deadline, startupDeadline;
    deadline.setSingleShot(true); startupDeadline.setSingleShot(true);
    auto autostart = [&] {
        if (autostartDone || quitting) return;
        autostartDone = true; startupDeadline.stop();
        if (qEnvironmentVariableIntValue("LUVAREK_NO_AUTOSTART") == 0 &&
            !QProcess::startDetached(luvarek::sibling("luvarek-autostart"), {}))
            std::cerr << "Cannot start XDG autostart\n";
    };
    QObject::connect(&startupDeadline, &QTimer::timeout, &app, autostart);
    auto failed = [&](Service &service) {
        if (quitting || stopping || !service.enabled || service.scheduled) return;
        if (&service == &wm) { ready = false; deadline.stop(); }
        if (service.uptime.isValid() && service.uptime.elapsed() >= 60000) service.failures = 0;
        if (++service.failures > 3) {
            std::cerr << service.name.toStdString() << ": restart limit reached\n";
            service.enabled = false;
            if (&service == &wm) app.exit(1);
            return;
        }
        service.scheduled = true;
        service.retry.start(1000 * service.failures);
        std::cerr << service.name.toStdString() << ": restarting (" << service.failures << "/3)\n";
    };
    auto enable = [&](Service &service) {
        if (service.executable.isEmpty() || !QFileInfo(service.executable).isExecutable()) {
            std::cerr << service.name.toStdString() << ": executable unavailable\n";
            if (&service == &wm) app.exit(1);
            return;
        }
        service.enabled = true;
        service.start();
    };
    for (auto *service : {&wm, &rox, &panel, &notifications, &polkit, &menu, &widgets, &picom, &xsettings}) {
        QObject::connect(&service->retry, &QTimer::timeout, &app, [&, service] {
            if (!quitting && !stopping) service->start();
        });
        QObject::connect(&service->process, &QProcess::started, &app, [&, service] {
            if (service == &wm) { wmOutput.clear(); deadline.start(8000); }
            if (service == &panel) panelOutput.clear();
        });
        QObject::connect(&service->process, &QProcess::errorOccurred, &app, [&, service](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) failed(*service);
        });
        QObject::connect(&service->process, &QProcess::finished, &app, [&, service](int code, QProcess::ExitStatus status) {
            if (quitting || stopping) return;
            if (service == &wm && ready && code == 0 && status == QProcess::NormalExit) { app.quit(); return; }
            // Exit 2 means an existing agent/notification service or unavailable session. Do not fight it.
            if ((service == &polkit || service == &notifications) && code == 2 && status == QProcess::NormalExit) {
                service->enabled = false; return;
            }
            failed(*service);
        });
        if (service != &wm && service != &panel) service->process.setProcessChannelMode(QProcess::ForwardedChannels);
    }
    // Optional services: never stop another desktop's compositor. A private process
    // is supervised by this session only, and disabled services have no worker.
    auto hasSelection=[](const QByteArray& prefix) {int screen=0;auto* c=xcb_connect(nullptr,&screen);if(!c||xcb_connection_has_error(c)){if(c)xcb_disconnect(c);return false;}auto n=prefix+QByteArray::number(screen);auto* a=xcb_intern_atom_reply(c,xcb_intern_atom(c,0,n.size(),n.constData()),nullptr);bool present=false;if(a){auto* r=xcb_get_selection_owner_reply(c,xcb_get_selection_owner(c,a->atom),nullptr);present=r&&r->owner;std::free(r);std::free(a);}xcb_disconnect(c);return present;};
    auto disable=[&](Service& s){s.enabled=false;s.retry.stop();s.scheduled=false;stop(s.process);s.failures=0;};
    QByteArray lastPicom, lastXsettings;
    bool wantedXsettings=false;
    bool wantedPicom = false, wantedWidgets = false;
    const QString desktopConfig = luvarek::configDir() + "/desktop.conf";
    QFileSystemWatcher optionalWatch;
    QTimer optionalDebounce, compositorWait;
    optionalDebounce.setSingleShot(true);
    optionalDebounce.setInterval(200);
    compositorWait.setSingleShot(true);
    int compositorAttempts = 0;
    auto syncOptional = [&] {
        if (!initialReady || quitting || stopping) return;
        if (QFileInfo::exists(desktopConfig) && !optionalWatch.files().contains(desktopConfig))
            optionalWatch.addPath(desktopConfig);
        QSettings conf(desktopConfig, QSettings::IniFormat);
        conf.sync();
        const bool want = conf.value("Picom/Enabled", false).toBool();
        const int radius = qBound(0, conf.value("Picom/Radius", 12).toInt(), 30);
        const double opacity = qBound(.9, conf.value("Picom/Opacity", 1.).toDouble(), 1.);
        const bool shadow = conf.value("Picom/Shadow", true).toBool();
        // Same default recipe as Fluxbox2-Essora 1.7.20, with adjustable
        // inactive opacity (100% default) and the Luvarek frame state rule.
        const auto content = QStringLiteral(R"PICOM(# Luvarek / Essora Project - Fluxbox2 1.7.20 profile
backend = "xrender";
vsync = true;
active-opacity = 1.0;
inactive-opacity = %1;
frame-opacity = 1.0;
inactive-opacity-override = false;
corner-radius = %2;
rounded-corners-exclude = [ "window_type = 'dock'", "window_type = 'desktop'", "fullscreen", "_LUVAREK_SQUARE = 1" ];
shadow = %3;
shadow-radius = 9;
shadow-opacity = 0.28;
shadow-offset-x = -3;
shadow-offset-y = -3;
shadow-exclude = [ "window_type = 'dock'", "window_type = 'desktop'", "_LUVAREK_BARE = 1" ];
fading = false;
blur-method = "none";
detect-rounded-corners = true;
detect-client-opacity = true;
wintypes: { dock = { shadow = false; }; desktop = { shadow = false; }; };
)PICOM").arg(QString::number(opacity, 'f', 2)).arg(radius).arg(shadow ? "true" : "false").toUtf8();
        const bool changed = want != wantedPicom || (want && content != lastPicom);
        if (changed) {
            disable(picom);
            wantedPicom = want;
            lastPicom = content;
            compositorAttempts = 0;
            compositorWait.stop();
        }
        if (want && !picom.enabled && picom.failures <= 3 &&
            picom.process.state() == QProcess::NotRunning && compositorAttempts < 12) {
            picom.executable = QStandardPaths::findExecutable("picom");
            if (picom.executable.isEmpty()) {
                std::cerr << "Picom is not installed (optional)\n";
                compositorAttempts = 12;
            } else if (hasSelection("_NET_WM_CM_S")) {
                if (++compositorAttempts < 12) compositorWait.start(350);
                else std::cerr << "Picom: another compositor owns this X display\n";
            } else {
                QString path = luvarek::configDir() + "/picom.conf";
                QSaveFile f(path);
                if (f.open(QIODevice::WriteOnly) && f.write(content) == content.size() && f.commit()) {
                    picom.arguments = {"--config", path};
                    enable(picom);
                } else {
                    std::cerr << "Cannot write Picom configuration\n";
                    compositorAttempts = 12;
                }
            }
        }
        const auto gtk=luvarek::GtkPreferences::read();
        const bool wantXsettings=gtk.sync&&gtk.xsettings;
        const QString xsPath=QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)+"/xsettingsd/xsettingsd.conf";
        if(QFileInfo::exists(xsPath)&&!optionalWatch.files().contains(xsPath))optionalWatch.addPath(xsPath);
        const auto xsDir=QFileInfo(xsPath).absolutePath();if(QDir(xsDir).exists()&&!optionalWatch.directories().contains(xsDir))optionalWatch.addPath(xsDir);
        QFile xsFile(xsPath);QByteArray xsContent;if(xsFile.open(QIODevice::ReadOnly))xsContent=xsFile.readAll();
        if(wantXsettings!=wantedXsettings){disable(xsettings);wantedXsettings=wantXsettings;lastXsettings.clear();}
        if(wantXsettings&&!xsContent.isEmpty()){
            if(!xsettings.enabled&&xsettings.failures<=3&&!hasSelection("_XSETTINGS_S")){
                xsettings.executable=QStandardPaths::findExecutable("xsettingsd");xsettings.arguments={"-c",xsPath};
                if(!xsettings.executable.isEmpty())enable(xsettings);
            }
            if(xsContent!=lastXsettings&&xsettings.process.state()==QProcess::Running&&!lastXsettings.isEmpty())::kill(xsettings.process.processId(),SIGHUP);
            lastXsettings=xsContent;
        }
        const bool show = conf.value("Widgets/Enabled", false).toBool();
        if (show != wantedWidgets) {
            wantedWidgets = show;
            if (show) { widgets.failures = 0; enable(widgets); }
            else disable(widgets);
        }
    };
    QDir().mkpath(luvarek::configDir());
    optionalWatch.addPath(luvarek::configDir());
    if (QFileInfo::exists(desktopConfig)) optionalWatch.addPath(desktopConfig);
    QObject::connect(&optionalWatch, &QFileSystemWatcher::directoryChanged, &app, [&](const QString &) { optionalDebounce.start(); });
    QObject::connect(&optionalWatch, &QFileSystemWatcher::fileChanged, &app, [&](const QString &) { optionalDebounce.start(); });
    QObject::connect(&optionalDebounce, &QTimer::timeout, &app, syncOptional);
    QObject::connect(&compositorWait, &QTimer::timeout, &app, syncOptional);
    QObject::connect(&deadline, &QTimer::timeout, &app, [&] {
        std::cerr << "WM readiness timeout\n";
        if (wm.process.state() != QProcess::NotRunning) wm.process.kill(); else failed(wm);
    });
    QObject::connect(&panel.process, &QProcess::readyReadStandardOutput, &app, [&] {
        panelOutput += panel.process.readAllStandardOutput();
        if (panelOutput.contains("LUVAREK_PANEL_READY\n")) autostart();
        if (panelOutput.size() > 8192) panelOutput = panelOutput.right(4096);
    });
    QObject::connect(&wm.process, &QProcess::readyReadStandardOutput, &app, [&] {
        wmOutput += wm.process.readAllStandardOutput();
        if (!ready && wmOutput.contains("LUVAREK_WM_READY\n")) {
            ready = true; deadline.stop();
            if (!initialReady) {
                initialReady = true;
                stopPreviousPicom();
                updateBusEnvironment();
                if (!qEnvironmentVariableIsEmpty("LUVAREK_MENU_SOCKET")) enable(menu);
                enable(panel); enable(rox); enable(notifications);
                if (qEnvironmentVariableIntValue("LUVAREK_NO_POLKIT") == 0) enable(polkit);
                startupDeadline.start(5000);syncOptional();
            }
        }
        if (wmOutput.size() > 8192) wmOutput = wmOutput.right(4096);
    });
    std::signal(SIGTERM, signalHandler); std::signal(SIGINT, signalHandler);
    QTimer signalTimer;
    QObject::connect(&signalTimer, &QTimer::timeout, &app, [&] { if (stopping) app.quit(); });
    signalTimer.start(100);
    QTimer::singleShot(0, &app, [&] { enable(wm); });
    const int result = app.exec();
    quitting = true;
    for (auto *service : {&wm, &rox, &panel, &notifications, &polkit, &menu, &widgets, &picom, &xsettings}) service->retry.stop();
    for (auto *service : {&widgets, &picom, &xsettings, &polkit, &notifications, &menu, &panel, &rox, &wm}) stop(service->process);
    return result;
}
