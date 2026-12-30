// SPDX-License-Identifier: GPL-3.0-or-later
#include "appearance.hpp"
#include "core.hpp"
#include "decoration.hpp"
#include "decorations.hpp"
#include "engine.hpp"
#include "panelsettings.hpp"
#include "ui.hpp"
#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QObject>
#include <QPalette>
#include <QProcess>
#include <QSettings>
#include <QSocketNotifier>
#include "shortcuts.hpp"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QTimer>
#include <csignal>
#include <functional>
#include <iostream>
#include <utility>
static volatile std::sig_atomic_t stopping = 0;
static void signalHandler(int)
{
    stopping = 1;
}
// Observe the application palette rather than the deprecated Qt6 signal.
class PaletteWatcher final : public QObject
{
  public:
    explicit PaletteWatcher(std::function<void()> refresh) : refresh_(std::move(refresh)) {}

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == qApp && event->type() == QEvent::ApplicationPaletteChange)
            refresh_();
        return QObject::eventFilter(watched, event);
    }

  private:
    std::function<void()> refresh_;
};
int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "xcb");
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    luvarek::setupApplication();
    luvarek::installAppearance(app);
    QSettings cfg(luvarek::configDir() + "/desktop.conf", QSettings::IniFormat);
    luvarek::Engine wm(luvarek::desktopCount(), cfg.value("Windows/Border", 2).toInt(),
                       cfg.value("Windows/TitleHeight", 36).toInt());
    // Move/resize anywhere: Super by default (as Plasma 6), Alt optionally.
    wm.dragModifier = cfg.value("Windows/DragModifier", "super").toString() == "alt"
                          ? XCB_MOD_MASK_1
                          : XCB_MOD_MASK_4;
    auto palette = [&]()
    {
        const auto p = app.palette();
        auto rgb = [](QColor c) { return c.rgb() & 0xffffffu; };
        auto blend = [](QColor a, QColor b, int percent)
        {
            return QColor((a.red() * (100 - percent) + b.red() * percent) / 100,
                          (a.green() * (100 - percent) + b.green() * percent) / 100,
                          (a.blue() * (100 - percent) + b.blue() * percent) / 100);
        };
        const auto bg = p.color(QPalette::Active, QPalette::Window),
                   text = p.color(QPalette::Active, QPalette::WindowText);
        wm.publishAuraColor(rgb(p.color(QPalette::Active, QPalette::Highlight)));
        wm.accentColor = rgb(p.color(QPalette::Active, QPalette::Highlight));
        wm.activeColor = rgb(bg);
        wm.activeText = rgb(text);
        wm.inactiveColor = rgb(p.color(QPalette::Inactive, QPalette::Window));
        wm.inactiveText = rgb(blend(p.color(QPalette::Inactive, QPalette::WindowText),
                                    p.color(QPalette::Inactive, QPalette::Window), 25));
        wm.outlineColor = rgb(blend(bg, text, 20));
        wm.activeOutline = cfg.value("Windows/Glow", true).toBool()
                               ? rgb(blend(bg, p.color(QPalette::Highlight), 60))
                               : wm.outlineColor;
    };
    palette();
    // 0.1.4-44: the decoration chosen in Config or by a global theme (Windows/Decoration);
    // empty, missing or broken means the built-in one. Reloaded when the setting or any of
    // its files change, like the other frame settings.
    std::shared_ptr<const luvarek::DecorationTheme> decoration;
    QString decorationKey = QStringLiteral("unset");
    auto refreshDecoration = [&]() -> bool
    {
        const QString id = cfg.value("Windows/Decoration").toString().trimmed();
        QString stamp;
        if (!id.isEmpty() && luvarek::validDecorationId(id))
            for (const auto &root : luvarek::decorationRoots())
            {
                const QDir dir(root + "/" + id);
                if (!QFileInfo(dir.filePath("decoration.json")).isFile())
                    continue;
                stamp = dir.absolutePath();
                for (const auto &f : dir.entryInfoList(QDir::Files, QDir::Name))
                    stamp += '|' + f.fileName() + ':' + QString::number(f.size()) + ':' +
                             QString::number(f.lastModified().toMSecsSinceEpoch());
                break;
            }
        const QString key = id + '#' + stamp;
        if (key == decorationKey)
            return false;
        decorationKey = key;
        std::shared_ptr<const luvarek::DecorationTheme> next;
        if (!id.isEmpty())
        {
            QString why;
            next = luvarek::findDecoration(id, &why);
            if (!next)
                std::cerr << "luvarek-wm: " << why.toStdString() << "; using the built-in decoration\n";
        }
        decoration = next;
        luvarek::Engine::Decoration g{};
        luvarek::applyDecorationGeometry(g, decoration.get());
        wm.buttonSlot = g.slot;
        wm.buttonMargin = g.margin;
        wm.buttonRank = g.rank;
        return true;
    };
    wm.paintTitle = [&](const luvarek::Engine::Decoration &d)
    { return luvarek::renderDecoration(d, decoration.get()); };
    refreshDecoration(); // before start(): adopted windows get the right frames at once
    PaletteWatcher paletteWatcher(
        [&]()
        {
            palette();
            wm.repaint();
        });
    app.installEventFilter(&paletteWatcher);
    if (!wm.start())
    {
        std::cerr << wm.error << '\n';
        return 1;
    }
    wm.publishAuraColor(app.palette().color(QPalette::Active, QPalette::Highlight).rgb() & 0xffffffu);
    auto refreshCorners = [&]()
    {
        cfg.sync();
        const bool cube=cfg.value("Compositor/Enabled",false).toBool()&&cfg.value("Compositor/Backend","xrender").toString()=="opengl"&&cfg.value("Compositor/Orbit",false).toBool()&&cfg.value("Compositor/OrbitDrag",false).toBool();
        if(cube)wm.ensureDesktopCount(4);
        // The frame must round with the same radius as the compositor that clips it.
        // The Picom keys remain only for setups that run Picom instead.
        const bool picom = cfg.value("Picom/Enabled", false).toBool();
        const bool native = cfg.value("Compositor/Enabled", true).toBool();
        const int next = wm.compositorActive() && (picom || native)
                             ? qBound(0, cfg.value(picom ? "Picom/Radius" : "Compositor/Radius", 12).toInt(), 30)
                             : 0;
        const bool left = cfg.value("Windows/ButtonsLeft", false).toBool();
        const bool newDecoration = refreshDecoration();
        if (next != wm.cornerRadius || left != wm.buttonsLeft || newDecoration)
        {
            wm.cornerRadius = next;
            wm.buttonsLeft = left;
            wm.repaint();
        }
        // dev28: title height and frame border without restarting the window manager.
        wm.setFrameMetrics(cfg.value("Windows/Border", 2).toInt(),
                           cfg.value("Windows/TitleHeight", 36).toInt());
    };
        // dev29: shortcuts from Config (~/.config/luvarek/shortcuts.json), re-read when it changes.
    namespace sc = luvarek::shortcuts;
        QString shortcutsStamp = "never";
    QStringList customCommands;
    auto refreshShortcuts = [&]()
    {
        const QFileInfo info(sc::path());
        const QString stamp =
            info.exists() ? info.lastModified().toString(Qt::ISODateWithMs) + QString::number(info.size())
                          : QStringLiteral("none");
        if (stamp == shortcutsStamp)
            return;
        shortcutsStamp = stamp;
        static const std::map<QString, luvarek::Engine::Bind> ids{
            {"menu", luvarek::Engine::Bind::Menu},
            {"run", luvarek::Engine::Bind::Run},
            {"window_menu", luvarek::Engine::Bind::WindowMenu},
            {"close", luvarek::Engine::Bind::Close},
            {"tile_left", luvarek::Engine::Bind::TileLeft},
            {"tile_right", luvarek::Engine::Bind::TileRight},
            {"maximize", luvarek::Engine::Bind::Maximize},
            {"restore_minimize", luvarek::Engine::Bind::RestoreOrMinimize},
            {"show_desktop", luvarek::Engine::Bind::ShowDesktop},
            {"monitor_left", luvarek::Engine::Bind::MonitorLeft},
            {"monitor_right", luvarek::Engine::Bind::MonitorRight},
            {"prev_desktop", luvarek::Engine::Bind::PrevDesktop},
            {"next_desktop", luvarek::Engine::Bind::NextDesktop},
            {"logout", luvarek::Engine::Bind::Logout},
            {"lock", luvarek::Engine::Bind::Lock},
            {"screenshot_full", luvarek::Engine::Bind::ScreenshotFull},
            {"screenshot_window", luvarek::Engine::Bind::ScreenshotWindow},
                        {"screenshot_area", luvarek::Engine::Bind::ScreenshotArea},
            {"clipboard", luvarek::Engine::Bind::Clipboard},
            {"overview", luvarek::Engine::Bind::Overview},
            {"switch", luvarek::Engine::Bind::Switch},
            {"switch_back", luvarek::Engine::Bind::SwitchBack}};
        const auto config = sc::load();
        std::vector<luvarek::Engine::Binding> next;
        for (const auto &action : sc::actions())
        {
            const auto id = ids.find(action.id);
            if (id == ids.end())
                continue;
            // The switcher keeps Alt+Tab whatever the file says: it ends when Alt is released.
            const auto keys = action.editable ? sc::keysFor(config, action.id) : action.defaults;
            for (const auto &text : keys)
                if (const auto k = sc::parse(text))
                    next.push_back({k->sym, k->mods, id->second});
        }
        customCommands.clear();
        for (int i = 0; i < config.custom.size(); ++i)
        {
            customCommands << config.custom[i].command;
            for (const auto &text : config.custom[i].keys)
                if (const auto k = sc::parse(text))
                    next.push_back({k->sym, k->mods, luvarek::Engine::Bind::Custom, i});
        }
        wm.setBindings(std::move(next));
    };
        wm.launchClipboard = []() { QProcess::startDetached(luvarek::sibling("luvarek-panel"), {"--clipboard"}); };
    wm.launchOverview = []()
    { QProcess::startDetached(luvarek::sibling("luvarek-panel"), {"--overview"}); };
    wm.launchCustom = [&](int index)
    {
        if (index < 0 || index >= customCommands.size())
            return;
        auto args = luvarek::commandLine(customCommands[index]);
        if (args.isEmpty())
            return;
        const QString program = args.takeFirst();
        QProcess::startDetached(program, args);
    };
    refreshShortcuts();
    QTimer corners;
    QObject::connect(&corners, &QTimer::timeout, &app, refreshShortcuts);
    QObject::connect(&corners, &QTimer::timeout, &app, refreshCorners);
    corners.start(1000);
    refreshCorners();
    wm.launchRun = []() { QProcess::startDetached(luvarek::sibling("luvarek-run"), {}); };
    wm.launchMenu = []() { QProcess::startDetached(luvarek::sibling("luvarek-menu"), {}); };
    // Ctrl+Alt+Esc asks through the normal logout dialog; it never drops the session.
    wm.launchLogout = []() { QProcess::startDetached(luvarek::sibling("luvarek-logout"), {}); };
    wm.launchLock = []()
    { QProcess::startDetached(luvarek::sibling("luvarek-settingsd"), {"--lock"}); };
    wm.launchScreenshot = [](const char *mode) {
        QProcess::startDetached(luvarek::sibling("luvarek-screenshot"),
                                {QString::fromLatin1(mode)});
    };

    luvarek::Switcher switcher(wm);
    wm.switcherShow = [&](const std::vector<luvarek::Engine::WindowInfo> &list, int index)
    {
        cfg.sync();
        switcher.setFlow(cfg.value("Compositor/Enabled", true).toBool() &&
                         cfg.value("Compositor/Flow", false).toBool() && wm.compositorActive(),
                         cfg.value("Compositor/FlowDuration",180).toInt());
        switcher.present(list, index);
    };
    wm.switcherSelect = [&](int index) { switcher.select(index); };
    wm.switcherHide = [&]() { switcher.dismiss(); };
    // The menu runs a nested event loop: never open it from inside Engine::dispatch().
    wm.windowMenu = [&](xcb_window_t w, int x, int y, const luvarek::Engine::MenuState &state)
    {
        QTimer::singleShot(0, &app,
                           [&wm, w, x, y, state] { luvarek::showWindowMenu(wm, w, x, y, state); });
    };

    QSocketNotifier notifier(wm.fd(), QSocketNotifier::Read);
    QObject::connect(&notifier, &QSocketNotifier::activated, &app,
                     [&]()
                     {
                         if (!wm.dispatch())
                             app.exit(1);
                     });
    // XCB replies may have queued events even after the socket was drained.
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &app,
                     [&]()
                     {
                         if (stopping)
                             app.quit();
                         else if (!wm.dispatch())
                             app.exit(1);
                     });
    timer.start(50);
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    std::cout << "LUVAREK_WM_READY" << std::endl;
    int rc = app.exec();
    notifier.setEnabled(false);
    wm.shutdown();
    return rc;
}
