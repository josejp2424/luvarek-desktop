# LUVAREK 0.1.6-dev20 — Dock reference layout and wallpaper

Base: user-provided 0.1.6-dev19 source. Stable 0.1.5 and session startup scripts unchanged.

## Implementation

- Both independent Dock layouts use factory slots based on the supplied 1600x900 Free Layout: X/width 0/200, 261/593, 930/462, 1444/156, thickness 50, bottom inset 8. Slots scale to available width (or height on vertical docks) and accommodate content hints where possible. Extremely crowded small screens still need GUI validation. Existing saved Free Layout positions and module thicknesses are preserved. Restore default layout removes the saved layout only; explicit appearance settings are not overwritten.
- Factory appearance follows the supplied panel.conf: transparent backgrounds, theme frame (25%), 14px radius, spacing 5, Rounded, Marbles, Stack, Nova, zoom 150, Genesis enabled. Explicit user values remain authoritative. The factory preset does not change the default desktop mode from Panel to Dock. Complete Dock and Panel + Dock retain their previous implicit defaults.
- Modular divider widgets are not inserted when hidden. Closely adjacent modular windows omit their facing frame edges; separated modules keep their individual theme outlines. The reported white line has not been reproduced in a graphical session.
- Empty locked task modules with TasksWhenEmpty=hide are unmapped in both layouts; their geometric slots are retained. Unlocking restores the edit outline. A stale XID is rejected, DestroyNotify removes the task immediately, the old preview/magnification are cleared, and the surface repainted. Minimized windows remain in the model. The exact reported visual artifact has not been reproduced.
- Theme application saves a readable wallpaper in ROX-Filer2-QT's existing QSettings file, keeps wallpaperMode, sets externalRefresh=true (supported by the inspected upstream ROX code), and requests --desktop-refresh if ROX is found and DISPLAY exists. The upstream ROX poll runs every 4500ms and can reload preferences even without changes: a compatibility trade-off, not a new Luvarek resident process. Older ROX builds without that option may need the immediate-refresh correction in ROX itself. CLI --no-wallpaper and the existing GUI checkbox preserve user wallpaper when deselected. A theme without wallpaper leaves it alone.

## Verification performed in this environment

- Standalone C++20 factory geometry test passed: exact reference proportions, multiple sizes, non-overlap and constrained geometry.
- Standalone effect policy, Nova physics and Genesis physics tests exited successfully.
- `python3 tools/i18n.py check`: 965 texts, 11 translation catalogs, zero problems (English is the original language).
- `bash -n` for modified/new smoke scripts passed.
- CMake configuration attempted, blocked at xcb-cursor, xcb-randr, xcb-xinput and xcb-xkb development dependencies. Qt6 development SDK is also absent. Full Qt6 compilation, CTest and X11/XLibre graphical tests were not run.
- New test `x11-dock-empty-tasks-smoke`, geometry/appearance tests and extended global theme smoke are provided for execution on Essora. The screenshot issues, actual wallpaper refresh, HiDPI, small-screen layouts, Genesis visual fidelity and real XEmbed clients need hardware/session validation.

No new required dependencies, binary builds or Debian packages included. No change to stable 0.1.5.
