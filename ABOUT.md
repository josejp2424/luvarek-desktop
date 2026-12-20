# LUVAREK Desktop Environment

**Essora Project · 0.1.7**

Optional RSS news: enable it in Luvarek Config → Panel → RSS feeds. Essora News is supplied by default but disabled; add, edit or remove channels and choose one in the clock calendar. Google News remains independent.

*Freedom to Create. Freedom to Explore.*

LUVAREK began in the early days of Essora as the idea of building our own desktop environment. It remained unpublished because the desktop layer was not complete. The progress of ROX-Filer2-Qt made this release possible: it manages the wallpaper, desktop icons and files as an independent project.

Our goal is a modern, lightweight and configurable GNU/Linux desktop, built in C++20, Qt6 and XCB. It is designed for Essora and other distributions, without requiring KDE Frameworks or systemd.

## Origin and ROX-Filer2-Qt

The project was not abandoned: the idea needed a desktop surface, not just a window manager. By giving ROX-Filer2-Qt responsibility for wallpaper, drive icons and file management, LUVAREK could concentrate on managing windows, workspaces, panels and the session. Both projects retain their own development and releases.

LUVAREK has its own window manager, session supervisor, panel, application menu, settings service, configuration center, notification daemon and authentication agent. It is not a fork of a larger desktop. The design favors small native components and event-driven updates over constant polling. Optional tools are used for tasks such as compositing, locking and audio rather than reinventing those functions.

## What the name represents

LUVAREK is a coined name, not a historical word. Its seven letters express our philosophy:

- L — Liberty
- U — Unity
- V — Vision
- A — Autonomy
- R — Respect
- E — Exploration
- K — Knowledge

Liberty means choosing how your desktop works; Unity means making its components feel consistent. Vision is the direction of the project, Autonomy is avoiding unnecessary dependencies, and Respect means honoring user choices and upstream authors. Exploration and Knowledge describe the freedom to experiment, learn and share improvements.

## Window and workspace overview

The overview is different from snapping. Rest the pointer briefly in the upper-left outer corner without pressing a mouse button. A view of the current workspace opens with window thumbnails and a row of workspaces. Click a window to activate it, drag it to another workspace, type to search, or press Esc to return. The corner can be disabled in Panel settings and is ignored during fullscreen use.

## Window snapping and keyboard navigation

For snapping, drag a window by its title bar. Left and right edges occupy half the available screen; the four corners occupy quarters; the top edge maximizes. An outline shows the target before release. Pull a tiled window away to restore it, or resize a shared edge to adjust neighboring tiled windows together. Alt+Tab switches windows, Super+D shows the desktop, and Super+Shift+Left/Right moves a window between monitors.

Window controls include minimize, maximize, fullscreen, keep above, moving windows to another workspace and showing them on every workspace. Right-click the title bar for the window menu. Super+arrow shortcuts move between halves, quarters and maximized states. Set frame width, title bar height, accent and left or right buttons in Config; window placement and resizing respect the monitor and application size hints.

## Panel and launchers

The panel can be arranged in Config: choose its position, width, height, icon sizes and the order of menu, launchers, tasks, tray, clock, CPU meter, separators and flexible spaces. Workspace sections show their own tasks. Right-click a launcher to edit, move or remove it; right-click an application in the menu to pin it. Drop local desktop files or executables to add them without an editing mode.

Task buttons can show icons alone or names with icons. Windows are grouped by application inside each workspace, with an optional mode that merges pinned launchers and running tasks. Hover over a task for thumbnails; click a thumbnail to activate its window or close it from the preview. Multiple monitors can have their own panels and task lists, while the main panel hosts the system tray.

## Luvarek Dock

Choose Panel only, Dock only or Panel + Dock in Config. Dock only includes Complete Dock, Modular Dock and Free Layout. Independent modules in the last two layouts allow per-screen positioning, sizing, locking and theme-aware surfaces. Nova, Expand and Carousel handle category overflow; application popups support search, paging and different arrangements. Genesis provides an optional two-stage startup animation.

## Application menu and command launcher

The menu groups applications by category and offers favorites, recommendations, search and alternative layouts. The resident menu refreshes when applications are installed or removed. Alt+Space or Alt+F2 opens the command launcher: search programs, recent files and configuration pages, calculate expressions, convert units, or run a command. The task previews show media playback controls when the application provides MPRIS.

## Clock and system tray

Click the clock for the calendar, recent notifications and optional Google News headlines by region. Scroll over the volume icon to adjust sound by five percent per step, middle-click to mute, or open the mixer and select an output. Battery information, brightness, keyboard layouts and hardware media keys appear or work when the relevant services and tools are available.

## Global themes and appearance

Global themes coordinate Qt6 colors, matching GTK3 styles, window decorations, menu, icons, cursors, notifications and optionally the panel. Luvarek is the default for new users; Marge, Ned, four Aquarelle Dyno variants and Dark Teal Collection are also included. Existing preferences are preserved. Preview changes in Config, create a theme from your desktop, and import or export .luvarek-theme files with author credits and licenses. GTK4/libadwaita is not fully themed.

Appearance is not limited to a single theme. Choose independent Qt and GTK themes, fonts, icon and cursor themes, cursor size and menu presets. The Follow GTK3 colors mode derives a Qt palette from GTK colors rather than interpreting all GTK CSS. Luvarek's matching GTK3 themes and Neon-Luvarek / Neon-Marge artwork retain upstream credits. When enabled, global themes can also apply their bundled wallpaper through ROX-Filer2-Qt and request a desktop refresh. Apply a selected theme from the page or with Config’s Apply or OK buttons.

## Desktop widgets and Luvarek Compositor

ROX-Filer2-Qt supplies the desktop background and storage icons. LUVAREK adds a lightweight clock or system-monitor widget above that background and below normal windows. Choose its position, width, refresh interval, CPU and memory information, optional weather and independent colors. Luvarek Compositor is enabled by default with XRender and can add rounded corners, soft shadows and transparency. OpenGL and advanced desktop effects are optional.

## Notifications and clipboard

Notifications have configurable position, monitor, duration, opacity and styles, with recent history and scheduled Do Not Disturb; critical alerts still appear. Super+V opens searchable clipboard history: restore, pin or delete entries and choose whether text is retained across sessions. Images stay in memory, and copies marked as secret by supported password managers are excluded. Clear saved history also removes pinned entries.

## Monitors and night light

The Screens page arranges monitors graphically and sets resolution, refresh rate, rotation, reflection, mirroring, extension and scaling where the driver supports them. Profiles remember connected monitor sets, and an unconfirmed change reverts. Night light uses XRandR gamma to warm the colors on a schedule or permanently; hardware and virtual machine support may vary.

## Screenshots, shortcuts and session

The screenshot window also includes an optional FFmpeg-based screen recorder for X11/XLibre. Print captures the whole screen, Alt+Print the active window and Shift+Print a selected area. Screenshots are saved as PNG and copied to the clipboard. In Shortcuts you can edit bindings and add commands. Autostart follows XDG entries. The session includes a Polkit authentication agent, configurable keyboard layouts, screen locking through an external locker, idle suspend and logout, restart or shutdown through supported system services.

The logout dialog has its own identity and confirms power actions in the same window. It can use the current ROX wallpaper, a custom image or the original Luvarek background, with adjustable dimming and soft blur. Screen lock and suspend depend on the installed locker and power services; compatible media applications can inhibit idle locking or suspend during playback.

## Compatibility and future

LUVAREK is developed on Essora GNU/Linux but is not restricted to it. Build with Qt 6.4 or later, using Essora's /opt/essora/qt6, system Qt or a custom prefix. X11 is the present architecture; support for native Wayland would require a new compositor and integration work, so no date is promised. Testing, translations, accessibility, efficient operation and community themes are important directions for the project.

LUVAREK currently runs on X11. Native Wayland support is not available yet; it is being considered for the future. Our priority is to improve stability, performance, accessibility and customization without losing the simplicity of the desktop.

## Languages

English, Spanish, Portuguese, French, German, Italian, Catalan, Hungarian, Russian, Arabic, Japanese and Chinese. English is the default. Full right-to-left desktop layout for Arabic still needs work.

GNU GPL-3.0-or-later · [essora.org](https://essora.org) · [LICENSES.md](LICENSES.md)

## Official appearance

The default global theme is **Luvarek** (ID `luvarek`), preserving the supplied palette, menu layout and dimensions, with `Luvarek-Dark-Teal` icons, `Luvarek-Essence-Forest` cursors and `essora-outline-teal` GTK3. Existing appearance settings are preserved. The bundled wallpaper is a reference; ROX controls the actual wallpaper. The selection palette targets at least 4.5:1 contrast.

In the compact menu, the wheel over the category tabs navigates categories; over the application grid it pages the current category only. The vertical application scrollbar and up/down controls move within that category.
