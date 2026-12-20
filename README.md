<div align="center">
  <img src="resources/luvarek-menu.svg" width="110" alt="LUVAREK logo">
  <h1>LUVAREK</h1>
  <p><strong>Desktop Environment</strong><br>by Essora Project</p>
  <p>Freedom to Create. Freedom to Explore.</p>
  <p><strong>Version 0.1.7</strong> · C++20 · Qt6 · X11 · GPL-3.0-or-later</p>
  <p><a href="https://essora.org">Website</a> · <a href="https://github.com/josejp2424/Rox-Filer2-QT">ROX-Filer2-Qt</a> · <a href="ABOUT.md">Project guide</a> · <a href="ABOUT.es.md">Guía en español</a> · <a href="CHANGELOG.md">Release notes</a> · <a href="https://sourceforge.net/projects/essora/files/Excalibur/Essora_Eos_Luvarek_beta-20261202_0158.iso">ISO Essora Luvarek</a></p>
</div>

For consistent ROX administrative-window colors and application icons, use ROX-Filer2-QT 1.0.18 or later together with Luvarek. The root launcher passes literal palette values rather than loading the user’s configuration as root.

In Config → Menu, choose a design from the visual gallery. The bundled static thumbnails provide a quick preview without launching menus. The active Qt6 palette is used by default; turn off **Follow active Qt6 theme** to use the selected preset's legacy colors. The cascade menu retains the native Qt menu sizing. This release remains X11/XLibre only.


<p align="center">
  <img src="resources/about/desktop_main.jpg" width="900" alt="LUVAREK running on Essora GNU/Linux with its desktop widget and panel">
</p>

## LUVAREK 0.1.7 — Luvarek Dock

LUVAREK 0.1.7 brings together the 0.1.6 development series: Complete Dock, Modular Dock and Free Layout, configurable system indicators, category search, the restored Genesis startup animation and global theme integration. See the [release notes](CHANGELOG.md#017--luvarek-dock-and-desktop-integration) and [release validation notes](RELEASE-VALIDATION.md).

Genesis runs in two stages: dock surfaces settle first, then category, workspace, launcher and task buttons fall and bounce independently.

Open **Luvarek Config → Panel → Luvarek Dock - Panel**. Choose the traditional panel (default), Dock only (the existing panel pieces in a separate translucent, inset dock style with application categories), or Panel and dock (a separate category dock on the opposite edge of the primary display). Dock settings are saved immediately when accepting this dialog. Existing panel dimensions, theme, visible pieces and launchers remain configurable on the Panel page.

The dock uses the installed XDG menu categories and menu favorites, including Desktop, System and All; pinned launchers also appear in Favorites. When categories exceed the available strip width, choose Luvarek Carousel (arrows and wheel, animated scrolling), Luvarek Expand (a floating two-row category picker with paging), or Luvarek Nova (floating falling and bouncing category icons with bounded physics; without composition or animation, uses Expand). The overflow picker does not change panel struts or move the system tray. Clicking a category opens applications in a fan, grid, vertical list or arc. Larger groups have page controls. Category popups use transparent ARGB windows with floating icons when a compositor is active; the fallback uses shaped static popups. The dock base follows the palette with translucency, independently of the traditional panel style. Hover magnification works like the macOS Dock: icon size follows the pointer continuously, neighbours move apart instead of overlapping and a label shows the name. It works in every mode, also on a single traditional panel (launchers, icon-only tasks and categories), with the XRender or OpenGL backend: it needs a running compositor and the animation option. One input-transparent layer draws the zoomed row while the real buttons keep clicks, drag and context menus; the bar keeps free room beside each zoomed row so its ends never cover other panel pieces. The fan opens as a curved column with names, grid and vertical list open on a plate pointing at the icon. The dock does not require Orbit to be enabled.

Modular Dock and Free Layout have independent theme-aware surfaces, configurable opacity, frames, spacing and radius, and text, circular or Marbles system indicators. Modules can be moved or resized, snapped to other modules or screen edges, and saved per screen. Modular Dock supports all four screen edges; Free Layout supports floating desktop widgets as well. Empty task modules can be hidden, and the dock layouts no longer create internal divider widgets. Traditional panels retain their optional separators.

Horizontal magnification is suspended on vertical and multi-lane strips. Autohide, independent applet placement across multiple docks and compositor-specific reflections are not implemented. The latest source still requires full Qt6 build and real-session validation, including GLX on hardware.

## LUVAREK 0.1.5 — Desktop in motion

<p align="center">
  <a href="https://www.essora.org/blog/screenshots/luvarek/video/luvarek-3d-20261214-003327-narrado-en.mp4">
    <img src="resources/about/cubo-htop.webp" width="1000" alt="Watch LUVAREK in action">
  </a>
</p>

<p align="center">
  <a href="https://www.essora.org/blog/screenshots/luvarek/video/luvarek-3d-20261214-003327-narrado-en.mp4">
    ▶ Watch LUVAREK in action — English narration
  </a>
</p>

*Luvarek Orbit running on Essora GNU/Linux with htop visible during a workspace transition. This is a real session capture, not a benchmark.*

Version 0.1.5 introduced the native compositor, optional OpenGL effects, native window decorations, panel themes, system monitor and an illustrated offline guide. See [the consolidated changelog](CHANGELOG.md#015--native-compositor-desktop-effects-and-system-integration).

## About LUVAREK

LUVAREK is an independent desktop environment developed by Essora Project. The idea started in the early days of Essora, when I wanted to build our own desktop instead of relying on an existing desktop environment. For a long time the project remained unpublished because the desktop layer was not complete.

The development of **[ROX-Filer2-Qt](https://github.com/josejp2424/Rox-Filer2-QT)** made it possible to finally bring the project together. ROX-Filer2-Qt takes care of file management, wallpaper, desktop icons and mounted drives, while LUVAREK provides its own window manager, panel, application menu, session manager, configuration center, notifications and other desktop services. Both projects remain independent.

The goal is to offer a modern, lightweight and configurable GNU/Linux desktop without requiring KDE Frameworks or systemd. LUVAREK was developed on Essora GNU/Linux, but it is designed to be built and used on other distributions as well.

## What does LUVAREK mean?

The name was created to express the ideas behind the project:

| Letter | Meaning |
| --- | --- |
| **L** | Liberty — the freedom to choose how your desktop works. |
| **U** | Unity — a consistent experience across desktop components. |
| **V** | Vision — a clear direction for the project. |
| **A** | Autonomy — independence and avoiding unnecessary dependencies. |
| **R** | Respect — for users, their preferences and upstream authors. |
| **E** | Exploration — the freedom to experiment and create. |
| **K** | Knowledge — learning and sharing improvements. |

## Window management and workspaces

LUVAREK has its own X11 window manager, written in C++ using XCB. It supports multiple virtual desktops, window switching, fullscreen, maximize, minimize, restore, keep above, window menus and configurable decorations. Windows can be moved between workspaces or displayed on every workspace.

Move the pointer to the **upper-left corner of the screen** to open the window and workspace overview. It can also be opened with Super or Super+W using the default shortcuts. Select a window, drag it to another workspace, or type to search by title or application name. The hot corner can be disabled in Luvarek Config.

<p align="center"><img src="resources/about/overview.jpg" width="900" alt="Window and workspace overview with live thumbnails"></p>

Window snapping is a separate feature: drag a window to the left or right edge to tile it to half the screen, to a corner to tile it to a quarter, or to the top edge to maximize it. A preview outline shows the destination. Tiled windows can be pulled away to restore their original size, and adjacent tiled windows can be resized along a shared edge. Super+arrow shortcuts provide keyboard-based tiling. Placement and tiling take multiple monitors into account.

## Panel and application menu

The native panel supports configurable position, width, height, alignment, icon sizes and component order. It includes launchers, grouped tasks, workspace sections, the system tray, clock, calendar and optional CPU meter, separators and flexible spaces.

Applications can be pinned from the menu or from running tasks. Launchers can be edited, removed, reordered or created manually; local `.desktop` files, scripts, executables and AppImages can be dropped onto the panel. Structural panel settings are handled in Luvarek Config rather than a separate edit mode.

Hover over a running task to see window thumbnails and, for compatible applications, MPRIS media controls. Scroll over the audio icon to adjust the volume in 5% steps or middle-click it to mute. Battery, brightness and keyboard-layout indicators depend on the available hardware and services. The clock popup includes a calendar, notification history and optional news headlines. In Config → Panel, enable RSS news to add up to 20 RSS 2.0 channels. Essora News is preconfigured but RSS is off by default; select a channel in the calendar, alongside Google News. Each channel has an independent offline cache.

<p align="center"><img src="resources/about/menu.jpg" width="720" alt="LUVAREK application menu with categories, pinned applications and recommendations"></p>

The application menu offers favorites, categories, recommendations, search and alternative layouts. Scroll over category tabs to switch categories, or over the application grid to browse the current category without switching away. Vertical application page controls provide another way to navigate longer lists. The menu refreshes when applications are installed or removed.

The command launcher (Alt+Space or Alt+F2 by default) can find applications, recent files and configuration pages, evaluate calculations, convert units or run commands.

## Luvarek Config and appearance

<p align="center"><img src="resources/about/panel_config.jpg" width="900" alt="Luvarek Config panel settings with live preview"></p>

Luvarek Config brings together global themes, appearance, windows, panel, menu, workspaces, desktop, Compositor, widgets, autostart, notifications, lock and power, screens, shortcuts and logout settings.

Global themes coordinate Qt6 palettes, GTK3 styles, icons, cursors, window decorations, menus and notification styles. Panel settings can also be included. Users can preview appearance changes, create a theme from their desktop, import or export `.luvarek-theme` files and select individual components. GTK3 colors can be used as the basis of a Qt palette; this is not a full CSS-to-Qt conversion. GTK4/libadwaita theming is not complete. The page’s Apply button, double-click, and the configuration window’s Apply or OK button can apply a selected global theme. Bundled wallpapers are integrated with ROX-Filer2-Qt’s desktop refresh when the wallpaper option is enabled.

The official global theme is **Luvarek**, with the supplied dark teal palette, `essora-outline-teal` GTK3 style, `Luvarek-Dark-Teal` icons and `Luvarek-Essence-Forest` cursors. A first login applies the default once; existing users keep their chosen appearance. See [artwork licensing notes](LICENSES.md) for the current redistribution status of the supplied resources.

Other bundled global themes include Marge, Ned, Aquarelle Dyno (dark, light and left-button variants) and Dark Teal Collection. The native Luvarek compositor is enabled by default with XRender; OpenGL and advanced effects are optional.

## Desktop, files and widgets

<p align="center"><img src="resources/about/rox.jpg" width="850" alt="ROX-Filer2-Qt file manager and its About dialog"></p>

[ROX-Filer2-Qt](https://github.com/josejp2424/Rox-Filer2-QT) is an essential part of the LUVAREK desktop experience, not just its file manager. It manages wallpaper, desktop shortcuts and drive icons. It is a separate runtime requirement, not a bundled component of this source tree. Both projects are developed independently but work closely together. For source code, installation instructions, updates and bug reports, visit the [ROX-Filer2-Qt repository](https://github.com/josejp2424/Rox-Filer2-QT).

<p align="center"><img src="resources/about/wallpaper_dialog.jpg" width="900" alt="ROX-Filer2-Qt desktop context menu and wallpaper chooser"></p>

LUVAREK provides its own desktop widget with mini-clock and system-monitor layouts, CPU and RAM usage, optional weather, customizable colors, width, position and refresh interval. Transparency is optional and requires a compositor.

## Native system monitor

Luvarek System Monitor provides CPU, memory, processes, sensors, storage and network views. Its read-only luvarek-smart engine reads supported disk diagnostics; health and remaining lifetime estimates depend on the device and available data. An optional panel applet shows live resource usage and storage information. See [system monitor documentation](systemmonitor/README.md).

## Notifications, displays and session tools

- Native notifications with configurable appearance, position, duration, monitor, history and scheduled Do Not Disturb.
- Searchable clipboard history (Super+V by default), with pinned entries and optional persistence of text across sessions.
- Screen arrangement, resolution, refresh rate, mirroring, rotation and saved monitor profiles, where supported by the driver.
- Night light using XRandR gamma adjustment, with scheduled or permanent operation.
- **Luvarek Studio** (`luvarek-studio`) combines screenshots, screen recording and video narration. Open Narrator in the third tab or run `luvarek-narrator` independently. `luvarek-recorder` opens the recording tab; completed recordings can be handed to Narrator. Existing Print shortcuts are unchanged. Narrator is constructed only when the third tab opens. The voice engine Edge TTS is optional: install the separately distributed `edge-tts` DEB, or use `pipx install edge-tts`. No automatic pip installation, embedded Python package or Edge TTS dependency is included in the desktop DEB. Piper and eSpeak NG remain alternative voice engines; FFmpeg is needed for voice decoding and rendering. Qt6 Multimedia development modules are needed to build Studio. English and Spanish narrator catalogs are provided; the ten remaining desktop languages have translated main controls, with English fallback for unfinished narrator messages.
- Screen recording in the same Qt6 window (`luvarek-screenshot --record`): X11/XLibre monitor selection, MP4/MKV/WebM/AVI, FPS, CRF, delay, optional system audio and cursor, pause/resume, tray controls and playback through the default video player. Install `ffmpeg` with x11grab and the selected codec; `pulseaudio-utils` and a PulseAudio-compatible server (including PipeWire-Pulse) are needed only for system audio. No Python or GTK3 is required for this tool. If recording fails, recover any remaining segments from the hidden `.luvarek-recording-*` folder in the chosen destination.
- Native Qt6 screenshot window with preview, delay, PNG saving and clipboard copying. Open Luvarek Screenshot from the application menu or run `luvarek-screenshot`. Print, Alt+Print and Shift+Print still capture directly.
- Configurable keyboard shortcuts, XDG autostart, keyboard layouts and a Polkit authentication agent.
- Session supervision, screen locking and idle suspend, using supported external lockers and power services.
- A dedicated logout interface with shutdown, restart and logout, configurable background, dimming and optional blur.

<p align="center"><img src="resources/about/logout.jpg" width="900" alt="LUVAREK logout dialog on the desktop"></p>

## Languages and built-in guide

LUVAREK includes English (default), Spanish, Portuguese, French, German, Italian, Catalan, Hungarian, Russian, Arabic, Japanese and Chinese. Translation and accessibility improvements are ongoing; full right-to-left desktop layout for Arabic is not yet complete.

**About LUVAREK** is an illustrated application available from the application menu and Luvarek Config. It explains the history, name, architecture, desktop features and future of the project in the user's language. It can also be opened by running `luvarek-about`. The project guides are available in [English](ABOUT.md) and [Spanish](ABOUT.es.md).

## Platform support and future development

LUVAREK currently targets **X11**. Native Wayland support is not available at this time. It is being considered for the future, but implementing it would require additional compositor and integration work. No release date is planned for Wayland support.

The current focus is improving the desktop's stability, efficiency, accessibility, translations and customization, while keeping its components small and independent. The screenshots show LUVAREK on Essora; wallpapers and some applications pictured belong to the Essora desktop installation and are not necessarily part of this repository.

## Build from source

A C++20 compiler, CMake, pkg-config, Qt 6.4 or later, Qt translation tools, the XCB development libraries and Polkit agent development headers are required. ROX-Filer2-Qt is required for the complete desktop session. Audio utilities and other desktop services are optional or needed for specific features.

Check dependencies and display the Debian/Devuan dependency command:

```sh
./dependencies.sh --check
./dependencies.sh --debian
```

Build with automatic Qt detection (preferring Essora's Qt at `/opt/essora/qt6` when present):

```sh
./build.sh
```

Alternative Qt configurations:

```sh
QT_MODE=system ./build.sh
QT_MODE=essora ./build.sh
QT_PREFIX=/opt/Qt/6.8.3/gcc_64 ./build.sh
```

For distributions that do not use Debian packages:

```sh
PACKAGE_DEB=0 ./build.sh
```

The build script runs automated tests. With Xvfb and xauth available it runs the full CTest suite; otherwise it runs the Qt smoke tests. A standard CMake installation can be performed separately after building, using the actual build directory and appropriate installation permissions.

## Debian packages

On Debian-based distributions, the build produces the following packages (architecture shown for amd64):

- `luvarek-desktop_0.1.7_amd64.deb` — desktop programs and configuration.
- `luvarek-artwork_0.1.7_all.deb` — artwork and global themes.

The packages are placed in `output/`. Run `./install.sh` as root on a Debian-based system to install the generated packages. Install [ROX-Filer2-Qt](https://github.com/josejp2424/Rox-Filer2-QT) separately, then select LUVAREK in an X11-compatible login manager or start a LUVAREK session using `startluvarek`.

## Contributing

Testing, bug reports, translations and improvements are welcome. When reporting a problem, include your distribution, Qt version, LUVAREK version, relevant logs and the steps needed to reproduce it. Please preserve the attribution and license of any third-party contribution.

The About application and the About page in Config also include a Donate menu for supporting Essora.

## License and credits

The LUVAREK code is licensed under the [GNU General Public License v3.0 or later](LICENSE). Third-party components retain their own licenses; see [LICENSES.md](LICENSES.md) and [theme credits](themes/docs/AUTHORS.md).

**Redistribution note:** the supplied `Luvarek-Dark-Teal` icon theme, `essora-outline-teal` GTK theme and associated theme wallpaper still need their upstream permissions and corresponding-source requirements verified before public redistribution. Their inclusion in this working source does not establish a license for them. See the official-theme section of [LICENSES.md](LICENSES.md). The rights to any third-party imagery depicted in the screenshots should also be checked before publication.

<div align="center">
  <strong>LUVAREK · Desktop Environment · Essora Project</strong><br>
  <em>Freedom to Create. Freedom to Explore.</em><br>
  <a href="https://essora.org">essora.org</a>
</div>

### Menu layout gallery

The 17 menu designs use bundled static PNG illustrations in Config, not live widgets or screenshots. The actual menu still follows the selected Qt6 palette (or preset colors). Selecting a different design loads its default dimensions; existing saved dimensions are retained on opening Config. Panorama presets default to 800 × 600.

### Native compositor

<p align="center"><img src="resources/manual/images/en/04-compositor.jpg" width="900" alt="Native compositor settings and effect controls"></p>

LUVAREK 0.1.5 includes its own `luvarek-compositor`, replacing the previous external compositor integration. It is enabled by default with the XRender renderer, which redraws only damaged, visible pixels and shows solid full-screen windows without composition; it includes optional window fade animations with configurable duration and an experimental native OpenGL backend with original GLSL antialiased corners and analytic shadows, fixed-function OpenGL fallback and XRender fallback. Luvarek Orbit adds an optional 3D workspace transition and interactive workspace cube (Ctrl+Alt+left mouse button), with adjustable duration and mouse sensitivity. Interactive Orbit automatically expands smaller workspace sets to four, uses wallpaper on uncached faces and caps, and displays the LUVAREK logo on the upper cap. The normal transition remains available with two workspaces. Luvarek Elastic adds optional elastic deformation when moving normal windows, with adjustable strength, using the GLSL renderer. Luvarek Aura adds an optional theme-colored halo around the active window, with adjustable intensity and GLSL rendering. Luvarek Dust adds optional particles when closing visible framed windows, with four styles and adjustable duration, density, size and speed. Luvarek Flow adds an optional animated perspective window switcher with bounded snapshots, native Qt6 painting and the existing Alt+Tab controls, on either compositor backend. Luvarek Frost adds optional GLSL backdrop blur for translucent windows with adjustable blur radius, intensity and independent normal-window and panel/menu opacity. Luvarek Panorama is the optional all-workspace overview. Motion FX adds selectable opening, closing, minimizing and restoring styles: fade, zoom, slide, fold and magic lamp. The compatibility manager warns before replacing conflicting choices and repairs legacy settings, keeping Orbit and Dust where possible. See [architecture, build and testing notes](compositor/README.md).

Window decorations are Luvarek's own Emerald-style format: `decoration.json` plus SVG images that follow the theme colours, with button order, sizes and an optional title background. Six ship with the global themes and can be chosen in Config → Windows; the window manager draws them itself, so they look the same with XRender, OpenGL or no compositor. See [themes/README.md](themes/README.md).

### Luvarek Panorama

<p align="center"><img src="resources/manual/images/en/03-overview.jpg" width="900" alt="Panorama workspace overview with window previews"></p>

Enable Panorama in Config → Compositor, then press Super+W (or use the existing overview shortcut/hot corner). All workspaces are shown in a responsive grid, with selectable window previews and drag-and-drop between workspaces. Search spans all workspaces; sticky windows appear once in the current workspace. Opening animation: 100–500 ms. Supports both native renderers and can run without composition. The classic overview remains the default. Unavailable or minimized window snapshots use cached previews or application icons. Panorama is implemented in the existing Qt6 panel, not a new compositor or external program.

### Offline help

<p align="center"><img src="resources/manual/images/en/06-shortcuts.jpg" width="900" alt="Keyboard shortcut configuration"></p>

Open Luvarek Config → Help (`luvarek-config --page help`) for the illustrated user guide in English and all eleven translated languages. It is embedded in the application and also installed in `share/doc/luvarek-desktop/manual/`. Super+W opens the overview on release of W; the shortcut remains editable.

[Luvarek Theme Creator 1.1.0](https://github.com/josejp2424/Luvarek-Theme-Creator) can import and edit native decorations. Optional format-1 fields preserve separate active/inactive backgrounds and caption colors, plus preferred frame metrics. Existing decorations remain valid.

### Panel themes

<p align="center"><img src="resources/manual/images/en/02-panel.jpg" width="900" alt="Panel configuration in Luvarek Config"></p>

Config → Panel → Panel theme selects **Classic** (default, existing palette and workspace groups) or **Luvarek Essora** (forest green gradient controls and a numbered workspace strip). Select Panel layout when applying the Essora global theme to also use its panel style and dimensions. Install the independent `luvarek-essora-theme` DEB (1.1.0-1 or later) for its GTK3 theme, SVG icons, native decoration, global theme and `/usr/share/backgrounds/luvarek-essora.jpg`. Since 0.1.5 these files are no longer owned by `luvarek-artwork`; install the standalone DEB before updating artwork 0.1.4-46 if you wish to keep the theme. The wallpaper is selected from the desktop separately. No existing user configuration is changed at installation.
