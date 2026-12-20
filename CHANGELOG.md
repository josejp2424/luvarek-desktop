# Changelog

## 0.1.7 — Luvarek Dock and desktop integration

LUVAREK remains a native C++20/Qt6 desktop for X11 and XLibre.

### Dock and panel

- Add Panel only, Dock only and Panel + Dock modes, with Complete Dock, Modular Dock and Free Layout for Dock only.
- In Modular Dock and Free Layout, system, categories, open applications and tray are independent native ARGB windows. Move and resize modules from their surfaces and edges, snap them to the screen and other modules, and save geometry, thickness and lock state per screen and layout.
- Support top, bottom, left and right edges, with appropriate work-area reservations. Floating free-layout modules can act as desktop widgets without reserving space.
- Add configurable independent module opacity, corner radius, spacing and theme-colored frames, as well as optional Frost exclusions and magnification controls. Modular and Free Layout share the Essora reference factory geometry, including transparent 50 px modules and preservation of explicit user preferences.
- Add text, circular and Marbles CPU, RAM and temperature indicators; improve vertical arrangements for system, categories, tasks and tray. Add native, square, rounded and Marbles icon shapes.
- Add continuous pointer-based magnification with non-overlapping icons, labels and click routing, compatible with the native XRender and OpenGL compositor backends. Horizontal magnification is suspended on vertical and multi-lane strips.
- Add application-category popups with fan, grid, vertical list and arc arrangements, paging, optional automatic closing, and type-to-search. Luvarek Carousel, Expand and Nova handle category overflow.
- Cache category lists and icons, avoid redundant rebuilding, improve popup opening and closing behavior, and preserve clicks during entrance animations.
- Allow switching dock modes and configurations live; keep task previews and task buttons synchronized when windows close, reject stale window IDs, and hide empty locked task modules without losing their slots.
- Remove internal divider widgets from Complete, Modular and Free layouts; retain traditional panel separators and theme frames. Improve XEmbed tray hosting, alpha visuals and selection handover.
- Add the Luvarek Dock - Panel configuration dialog with scrollable options, dock lock and restore-defaults controls, and a custom logout icon option.
- Restore the two-stage Genesis startup animation across dock layouts: independent surfaces settle first, then application, menu, category, workspace and task icons fall and bounce. Preserve opacity and configurable duration, gravity, bounce and rotation; wait for the compositor when necessary.

### Themes, configuration and session

- Apply the selected global theme from its own Apply button, by double-clicking, or from Config's main Apply and OK buttons. Save it after the other pages and reload the affected preferences.
- Integrate bundled global-theme wallpapers with ROX-Filer2-Qt's settings and external refresh, preserving the scaling mode. The theme command supports `--no-wallpaper`.
- Correct the official Luvarek theme palette and migrate the legacy `luverak` ID without listing obsolete duplicates. Retain existing user appearance settings; apply the official theme on first login.
- Support JPEG and WebP wallpaper archives and preserve supplied theme data, artwork, cursors and native decorations.
- Run and supervise luvarek-settingsd as part of the Luvarek session. Remove its obsolete XDG autostart entry on upgrades and avoid duplicate instances.
- Improve work-area constraints for normal windows and dialogs, keeping fullscreen windows exempt.
- Add a localized Logout desktop entry and a symbolic logout icon that follows the theme.

### About, translations and maintenance

- Add Donate in the standalone About application and Config's About page, with PayPal browser and QR options and the project's configured cryptocurrency addresses.
- Retain English and all eleven translated languages, including the new dock, theme and donation strings.
- Repair 42 broken icon aliases in the bundled Neon-Luvarek and Luvarek-Dark-Teal icon themes.
- Add regression checks for dock geometry, category interactions, window cleanup, wallpaper refresh, tray handover, Genesis startup and dock dividers.

### Validation

## 0.1.5 — Native compositor, desktop effects and system integration

Changes since the public 0.1.4 release (which included development revision 0.1.4-11).

### Native compositor and desktop effects

- Replaced external compositor integration with Luvarek's own C++20/X11 compositor, enabled by default using XRender. Includes rounded corners, soft shadows, inactive-window opacity and event-driven partial redraw of visible damaged regions.
- Added optional native OpenGL/GLSL rendering, antialiased corners and analytic shadows, with fixed-function and XRender fallback and automatic recovery from transient rendering failures.
- Added Luvarek Orbit: animated 3D workspace transitions and an interactive cube (Ctrl+Alt+left mouse button), with wallpaper on unvisited faces, adjustable sensitivity and duration, and automatic expansion to four workspaces when required.
- Added optional Elastic window movement, Aura focus glow, Dust close particles (Dust, Pixel, Gravity and Vortex), and Frost backdrop blur with independent window and panel/menu opacity. These effects require OpenGL shaders.
- Added Flow, an animated perspective Alt+Tab switcher, and Panorama, a searchable all-workspace overview with drag-and-drop window movement. Both support XRender and OpenGL; classic modes remain available.
- Added Motion FX with independent open, close, minimize and restore styles: Fade, Zoom, Slide, Fold and Magic Lamp. XRender uses fade fallback.
- Added centralized effect compatibility handling, confirmation before conflicting changes, and repair of incompatible saved settings. Direct fullscreen display bypasses composition for suitable games and video; Orbit and direct fullscreen are mutually exclusive.
- Reworked compositor controls with theme-aware sliders; fixed inactive-window opacity for managed frames and improved overview shortcut handling and XKB autorepeat compatibility.

### Appearance and panel

- Added native Emerald-style, data-driven window decorations, with SVG/PNG button images, configurable layouts, title backgrounds, active/inactive colors and frame geometry. Six decorations are included with the global themes; no external window decorator is required.
- Added compatibility with Luvarek Theme Creator 1.1.0, including fixed-color decorations and preferred frame dimensions; adaptive decorations continue to follow the active palette.
- Added Classic and Luvarek Essora panel styles, live schematic previews, rounded forest-green controls and compact numbered workspaces. Classic remains the default.
- Unified native tray applet and StatusNotifier button dimensions, using a shared icon extent bounded by panel height. XEmbed clients retain their own drawing.
- Kept the independent Luvarek Essora theme package separate from luvarek-artwork to avoid duplicate file ownership. Install luvarek-essora-theme before upgrading if you want to retain that theme.

### System monitor and calendar

- Added a native Qt6 system monitor with CPU, memory, processes, sensors, storage and network views, based on the Essora Monitor design.
- Added the original read-only luvarek-smart library for ATA/SATA, NVMe, SCSI/SAS and eMMC diagnostics, with health and estimated remaining lifetime where supported. Privileged disk reads and confirmed process signals use dedicated helpers.
- Added an optional system monitor tray applet with original Essora status icons and a live hover tooltip showing CPU, RAM, temperatures, mounted-drive free space and available disk health data.
- Added optional RSS feeds in the calendar, with Essora News preconfigured, up to 20 custom channels, individual caches and article links. RSS remains disabled by default.

### Documentation, reliability and packaging

- Added an offline illustrated user guide in all 12 supported languages, with 72 real screenshots, accessible from Config → Help.
- Isolated panel control sockets per session and restricted access to the owning user; fixed orphaned settings daemons after X server shutdown.
- Expanded automated coverage for rendering, effects, decorations, theme validation, panel isolation, overview shortcuts, disk diagnostics and localized documentation.
- Updated build requirements for the native compositor and Qt6 SVG decorations. Existing application and user settings remain supported.

LUVAREK remains an X11/XLibre desktop. Advanced OpenGL effects are experimental and depend on driver capabilities. The final release source still requires a full Qt6 build and session validation, including real GPU and storage hardware testing.

## 0.1.4 — Luvarek Studio and menu customization

- Added a static visual gallery of menu layouts, redesigned Panoramic menu and native Qt palette support.
- Introduced Luvarek Studio with screenshot capture, screen recording and video narration in one Qt6 interface.
- Added recording controls, waveform timeline, numbered narration segments, optional Edge TTS and improved long-script reliability.
- Improved localization, dependency setup and regression coverage.
- See the [original 0.1.4 release notes](https://github.com/josejp2424/luvarek-desktop/releases/tag/v0.1.4) for the complete historical details.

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
