# Changelog

## 0.1.4-11 — Luvarek Studio, menu customization and narration reliability

Changes since the 0.1.3 release.

### Application menu and configuration

- Added a lightweight visual gallery of 17 built-in menu presets, using bundled static illustrations instead of opening live menus or scanning applications in Config.
- Expanded menu and icon sizing options and improved the pagination of the Windows Start and Outline grid layouts.
- Added a redesigned Panoramic menu with categories, horizontal application tiles, and a search, profile, clock and places sidebar. Retained the previous grid design as Grid Sidebar.
- Restored Panorama Smoke and Panorama GTK3 presets, including their original 800 × 600 dimensions and places column; honor the hidden-favorites setting.
- Renamed visible cascade presets to Luvarek Cascade while preserving legacy preset IDs for existing configurations.
- Improved menu resource lookup, preserving custom presets and preventing older installed presets from overriding explicitly selected resource directories.
- Preserve saved menu settings when opening Config, load preset dimensions when switching layouts, and retain native Qt6 palette support with optional preset-specific colors.
- Updated application launchers and added a dedicated Luvarek Config icon.

### Luvarek Studio and screenshots

- Introduced Luvarek Studio, combining screenshots, screen recording and video narration in a native Qt6 interface.
- Added screenshot preview, capture modes, configurable delay, PNG saving, clipboard copying and opening the output folder. Existing Print, Alt+Print and Shift+Print shortcuts and direct capture modes remain available.
- Added a screen recorder for the entire X11 desktop or a selected monitor, with MP4, MKV, WebM and AVI formats, configurable frame rate, quality, start delay, cursor visibility, optional system audio and output directory.
- Run FFmpeg asynchronously, display the encoded duration, and support tray controls, pause/resume and joining recording segments without re-encoding. Preserve temporary recovery files when recording fails and prevent closing during recording.
- Added direct handoff of completed recordings to Narrator, with protection for unsaved projects, and separate Studio, Recorder and Narrator launchers.
- Adapted the Studio interface to smaller displays with scrollable content, responsive panels and the native Qt palette.
- Screen recording retains the workflow of Essora Lumivio and Essora Screen Recorder by josejp2424 (GPL-3.0).

### Video Narrator

- Integrated Video Narrator 0.3.4, with video preview, script language selection, translation, voice configuration and export tools.
- Added a video track, FFmpeg-decoded audio waveforms and timeline zoom. Waveforms appear once audio is available.
- Added numbered narration segments, editable start times, a save-and-add-next workflow, and visible clip numbers. Preserve drafts when switching segments, playing, saving or exporting; keep dragged clips within the video.
- Improved reliability for long narration scripts: split Edge TTS requests at sentence or word boundaries using a UTF-8 byte limit, generate blocks sequentially, use adaptive timeouts and retry failed blocks up to three times.
- Join generated MP3 blocks automatically with FFmpeg without re-encoding, keeping a single timeline clip and the existing voice-cache keys. Show block and retry progress in supported UI languages.
- Replace existing exports atomically on Linux, and retain standalone Narrator operation.
- Edge TTS remains optional and is detected on demand. Piper and eSpeak NG remain optional alternatives. FFmpeg is required for recording and audio rendering; no automatic pip installation is performed.

### Localization, build and testing

- Added localized Studio and Narrator launchers and controls. Narrator has English and Spanish catalogs and translations of main controls in the other ten supported desktop languages, with English fallback for unfinished messages.
- Added GUI and menu regression tests and an offline long-narration regression test using a simulated Edge CLI, real FFmpeg and an injected transient failure.
- Corrected the packaged Narrator virtual version and improved the menu and waveform build paths.
- Updated the dependency helper for Essora, Debian/Devuan and Void Linux, including Vulkan and X11/XCB development headers, Polkit, Qt6 Multimedia, translation tools and test utilities. Essora's Qt SDK can be reused without installing Debian's Qt development packages.

This release remains X11/XLibre-based. Native Wayland support is not included. Live Edge TTS synthesis and the Void Linux build still require verification.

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
