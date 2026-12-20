# LUVAREK 0.1.6-dev17 — Validation / known limitations

Base: the supplied 0.1.6-dev16 source, not the stable 0.1.5 release. No session-start, system configuration, packaging, artwork or third-party code changes.

## Implemented in this candidate

- `core/dockappearance.hpp` stores one style for each module in `panel.conf`. The frame uses either the Qt foreground or accent color. In addition to the three requested presets, the two independent switches naturally allow a frame-only preset. Existing complete and combined dock presentations retain their previous appearance. The default icon spacing is 5 logical pixels for each independent module; legacy panel spacing is retained.
- `panel/dockappearance.hpp` draws the module surface using QPainter and the current palette. `ModuleWindow` clears its own pixels and retains the existing edit overlay. A compositor is required for real alpha transparency; visible surfaces fall back to opaque colors without one. Frost opt-out is sent to the compositor via `_LUVAREK_NO_FROST`, also automatically for invisible backgrounds. Frost itself still requires its existing OpenGL support.
- XEmbed uses the alpha-capable XRender visual when available; fallback is the root visual if no suitable ARGB host can be created. On a panel/module transition the old native host and its slots are released and replaced. Clients that implement the MANAGER notification can request docking again. Real application behavior has not been tested; a client that does not reconnect may require restarting that applet. 24-bit clients remain opaque and use the theme's window color in their slots. SNI remains the existing independent D-Bus implementation.
- Text, circular and Marbles indicators are drawn from the existing local metrics, with a device-pixel-ratio-aware pixmap and the existing individual visibility switches. Temperature is displayed in degrees; the gauge fill uses a 0–100°C visual scale.
- The configuration dialog keeps existing keys and groups the controls in scrollable sections, with separate appearance settings. Dimensions remain on the parent Panel settings page to avoid duplicate controls. The per-module magnification switch currently applies to categories and application tasks only; System and Systray do not have their own magnification engine in this candidate. The larger effect and layout rework stays deferred to dev18.

## Static and limited native checks actually performed

- `python3 tools/i18n.py check`: 964 texts, 11 languages, 0 problems (English source text is the twelfth language). New translations are not reviewed by native speakers.
- `bash -n tests/dock-tray-handover-smoke.sh`: passed.
- `g++ -std=c++20 -Wall -Wextra tests/panel-tray-slots-smoke.cpp -lxcb`: compiled the synthetic test client only, not the panel.
- `tests/effect-policy-model.cpp` and `tests/nova-physics-model.cpp`: built and executed independently with GCC; both returned success.

## Full compilation and ctest

Not completed. CMake configuration stopped at missing development packages `xcb-cursor`, `xcb-randr`, `xcb-xinput`, `xcb-xkb`. Qt6 development files and XCB Render headers are also absent. The attempted apt repository refresh timed out. No full Qt6 target, compositor or `ctest` suite could be built/run in this environment. The two new CTest tests are registered but not executed: `qt-dock-appearance-model` and `x11-dock-tray-handover-smoke`. The latter exercises new selection owners and newly docked synthetic clients, not real clients automatically reacquiring the selection.

## Real session checks remaining

1. Build with Essora Qt6 and native Qt6 6.4+. Run the complete CTest suite, including both new tests and the existing dock module/slot tests. No existing tests were removed.
2. Under XRender and OpenGL, check every module with light/dark themes, different frame/background combinations, the transparent edit overlay, independent spacing, and Frost (no rectangular blur when the background is disabled). Verify resize, saved positions, Genesis and Magnifier.
3. Switch Panel → Modular Dock → Free Layout → Complete Dock → Panel + Dock → Panel with nm-applet, volumeicon or other actual XEmbed clients running. Confirm reacquisition, no duplicate tray, no native-window artifacts, and working SNI. Repeat with a 24-bit client and an alpha client.
4. Check indicators and dialog at 720/768 px, HiDPI and multiple monitors. Neither graphical rendering nor real-client tray reacquisition is claimed to pass yet.

Treat this archive as a development candidate, not a validated public release.
