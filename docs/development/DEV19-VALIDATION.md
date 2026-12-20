# LUVAREK 0.1.6-dev19 — Genesis recovery

Base: supplied dev18 archive. The stable 0.1.5, session launcher, tray selection, orientation, packaging and themes are unchanged.

## Diagnosis and changes

- In dev16/dev17, independent modules were put in `groups`, but their buttons were not put in the `buttons` list. Dev18 additionally enabled DrawChildren for those module snapshots, so the whole module fell as one image. The original shared dock used separate button sprites. Dev19 explicitly captures both layers for each presentation. The surface includes nonanimated Qt children; the captured button regions are replaced by surface-only pixels, without hiding or moving live buttons. Hidden and scrolled-out buttons are excluded. The menu/logout, workspace selectors, category icons, launcher and task buttons have independent sprites; tray and metric widgets remain on their surfaces. Native XEmbed window pixels may not be captured by QWidget::render; real tray-client rendering during the animation is still unverified.
- The surface phase ends at 40% of the configured duration. Buttons start at 40–53%, then fall, rebound and optionally rotate. The exact phase timings are a dev19 implementation choice. Gravity, bounce, rotation and duration settings remain unchanged. Captures use the widget device pixel ratio. Each host's opacity is restored on completion or cancellation. Reconfiguration and screen geometry changes cancel the effect before changing windows.
- Startup used to consume the session marker before attempting Genesis once at 850 ms. Now it waits 850 ms, then retries every 250 ms for a maximum of 12 seconds, stopping after an actual start. The marker is written after success. This still requires the session socket environment, a composited dock, enabled Genesis/animation settings and a locked modular/free layout. Manual preview still uses the saved settings and does not require the startup checkbox. No changes to `session/main.cpp` or other startup scripts.
- No animation of files or drive icons belonging to ROX-Filer2-QT is present in the supplied Luvarek sources. Recovery covers the Dock, including its Desktop category and workspace buttons. If separate desktop file icons are the intended effect, inspect the matching ROX source and integration before implementing anything there.

## Checks actually performed

- Native Genesis physics model compiled with g++ C++20 and passed: surface phase before button phase, bounded stagger for up to 100 sprites, zero final offset/rotation, configurable gravity, bounce and rotation.
- Existing native Nova physics and effect-policy models built and passed.
- `python3 tools/i18n.py check`: 965 texts, 11 translated catalogs, 0 problems (English is the twelfth language). No new UI strings; all existing catalogs retained.
- `bash -n tests/genesis-startup-smoke.sh`: passed.
- Added CTest targets for Qt sprite capture, X11 capture and opacity restoration, and actual WM/panel/compositor delayed-start and preview across Complete, Modular and Free layouts. These Qt/X11 tests are NOT executed here.
- CMake with BUILD_TESTING=ON stopped at missing pkg-config modules xcb-cursor, xcb-randr, xcb-xinput, xcb-xkb. Qt6 development headers are also absent. Full compilation, CTest and graphical validation are pending; this is an uncompiled development candidate.

## Verify on Essora

Build as usual, run CTest and use Luvarek Config → Panel → Luvarek Dock - Panel → Animations → Preview Genesis. Enable Luvarek Genesis and Animated icons, save, log out and back in. Check the surfaces settle first, the icons fall independently and bounce, and every window becomes visible again. Repeat in Complete Dock, Modular Dock (including vertical), Free Layout and Panel + Dock, using XRender and OpenGL. Verify tray restoration, high DPI, multiple monitors, and theme transparency. Check any independent ROX desktop icon behavior separately. Dev17/18 outstanding limitations remain.
