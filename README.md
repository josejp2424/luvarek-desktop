<div align="center">
  <img src="resources/luvarek-menu.svg" width="110" alt="LUVAREK logo">
  <h1>LUVAREK</h1>
  <p><strong>Desktop Environment</strong><br>by Essora Project</p>
  <p>Freedom to Create. Freedom to Explore.</p>
  <p><strong>Version 0.1.4-11</strong> · C++20 · Qt6 · X11 · GPL-3.0-or-later</p>
  <p><a href="https://essora.org">Website</a> · <a href="https://github.com/josejp2424/Rox-Filer2-QT">ROX-Filer2-Qt</a> · <a href="ABOUT.md">Project guide</a> · <a href="ABOUT.es.md">Guía en español</a> · <a href="CHANGELOG.md">Release notes</a></p>
</div>

For consistent ROX administrative-window colors and application icons, use ROX-Filer2-QT 1.0.18 or later together with Luvarek 0.1.3. The root launcher passes literal palette values rather than loading the user’s configuration as root.

In Config → Menu, choose a design from the live visual gallery. All 17 built-in presets are retained; the thumbnails use the same Qt6 widgets as the actual menu, the current theme and the pending icon size and dimensions. The active Qt6 palette is used by default; turn off **Follow active Qt6 theme** to use the selected preset's legacy colors. The cascade menu retains the native Qt menu sizing. This development revision remains X11/XLibre only.


<p align="center">
  <img src="resources/about/desktop_main.jpg" width="900" alt="LUVAREK running on Essora GNU/Linux with its desktop widget and panel">
</p>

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

Hover over a running task to see window thumbnails and, for compatible applications, MPRIS media controls. Scroll over the audio icon to adjust the volume in 5% steps or middle-click it to mute. Battery, brightness and keyboard-layout indicators depend on the available hardware and services. The clock popup includes a calendar, notification history and optional news headlines.

<p align="center"><img src="resources/about/menu.jpg" width="720" alt="LUVAREK application menu with categories, pinned applications and recommendations"></p>

The application menu offers favorites, categories, recommendations, search and alternative layouts. Scroll over category tabs to switch categories, or over the application grid to browse the current category without switching away. Vertical application page controls provide another way to navigate longer lists. The menu refreshes when applications are installed or removed.

The command launcher (Alt+Space or Alt+F2 by default) can find applications, recent files and configuration pages, evaluate calculations, convert units or run commands.

## Luvarek Config and appearance

<p align="center"><img src="resources/about/panel_config.jpg" width="900" alt="Luvarek Config panel settings with live preview"></p>

Luvarek Config brings together global themes, appearance, windows, panel, menu, workspaces, desktop, Picom, widgets, autostart, notifications, lock and power, screens, shortcuts and logout settings.

Global themes coordinate Qt6 palettes, GTK3 styles, icons, cursors, window decorations, menus and notification styles. Panel settings can also be included. Users can preview appearance changes, create a theme from their desktop, import or export `.luvarek-theme` files and select individual components. GTK3 colors can be used as the basis of a Qt palette; this is not a full CSS-to-Qt conversion. GTK4/libadwaita theming is not complete.

The official global theme is **Luvarek**, with the supplied dark teal palette, `essora-outline-teal` GTK3 style, `Luvarek-Dark-Teal` icons and `Neon-Marge` cursors. A first login applies the default once; existing users keep their chosen appearance. See [artwork licensing notes](LICENSES.md) for the current redistribution status of the supplied resources.

Other bundled global themes include Marge, Ned, Aquarelle Dyno (dark, light and left-button variants) and Dark Teal Collection. Picom is optional and can provide rounded corners, soft shadows and configurable inactive-window opacity.

## Desktop, files and widgets

<p align="center"><img src="resources/about/rox.jpg" width="850" alt="ROX-Filer2-Qt file manager and its About dialog"></p>

[ROX-Filer2-Qt](https://github.com/josejp2424/Rox-Filer2-QT) is an essential part of the LUVAREK desktop experience, not just its file manager. It manages wallpaper, desktop shortcuts and drive icons. It is a separate runtime requirement, not a bundled component of this source tree. Both projects are developed independently but work closely together. For source code, installation instructions, updates and bug reports, visit the [ROX-Filer2-Qt repository](https://github.com/josejp2424/Rox-Filer2-QT).

<p align="center"><img src="resources/about/wallpaper_dialog.jpg" width="900" alt="ROX-Filer2-Qt desktop context menu and wallpaper chooser"></p>

LUVAREK provides its own desktop widget with mini-clock and system-monitor layouts, CPU and RAM usage, optional weather, customizable colors, width, position and refresh interval. Transparency is optional and requires a compositor.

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

A C++20 compiler, CMake, pkg-config, Qt 6.4 or later, Qt translation tools, the XCB development libraries and Polkit agent development headers are required. ROX-Filer2-Qt is required for the complete desktop session. Picom, audio utilities and other desktop services are optional or needed for specific features.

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

- `luvarek-desktop_0.1.4-11_amd64.deb` — desktop programs and configuration.
- `luvarek-artwork_0.1.4-11_all.deb` — artwork and global themes.

The packages are placed in `output/`. Run `./install.sh` as root on a Debian-based system to install the generated packages. Install [ROX-Filer2-Qt](https://github.com/josejp2424/Rox-Filer2-QT) separately, then select LUVAREK in an X11-compatible login manager or start a LUVAREK session using `startluvarek`.

## Contributing

Testing, bug reports, translations and improvements are welcome. When reporting a problem, include your distribution, Qt version, LUVAREK version, relevant logs and the steps needed to reproduce it. Please preserve the attribution and license of any third-party contribution.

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
