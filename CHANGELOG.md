# Changelog

## 0.1.3 — Theme and application icon fixes

- Preserve a validated ROX root palette in the Luvarek Qt style, including during deferred updates and appearance watcher notifications.
- Isolate appearance regression tests from installed session plugins and settings; verify the inherited palette across colour groups and subsequent theme changes.
- Resolve named application icons through XDG, hicolor, pixmaps and Flatpak icon paths.
- Rebuild resident menus when icon themes change.
- Remove obsolete theme aliases and menu paths; recover unavailable built-in themes generically.
- Store panel theme icons by name, recover legacy icon paths, and fall back to desktop-entry icons or application-specific defaults without replacing custom image paths.

## 0.1.2 — Initial public release

The initial release of LUVAREK Desktop Environment by Essora Project.

- Independent C++20/Qt6 desktop environment for X11 with its own XCB window manager, session supervisor and configuration center.
- Window and workspace overview, upper-left hot corner, window snapping in halves and quarters, configurable decorations and keyboard shortcuts.
- Configurable panel with launchers, grouped tasks, live previews, MPRIS controls, system tray, clock, calendar and volume-wheel controls.
- Application menu with favorites, categories, search, recommendations and independent application scrolling with vertical navigation controls.
- Command launcher with application and file search, calculations and unit conversions.
- ROX-Filer2-Qt integration for file management, wallpaper, desktop icons and mounted drives.
- Global themes, Qt6/GTK3 appearance integration, icon and cursor selection, live previews and optional Picom compositing.
- Desktop clock and system monitor widgets with customizable colors and optional weather.
- Notifications, Do Not Disturb, clipboard history, monitor profiles, night light, screenshots, autostart, Polkit and session power controls.
- Illustrated About LUVAREK application and documentation, with support for 12 languages.
- Portable Qt SDK detection, build scripts, automated tests and Debian desktop/artwork packaging.

Native Wayland support is not available in this release. It is being considered for future development.
