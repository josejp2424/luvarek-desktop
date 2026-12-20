# LUVAREK 0.1.6-dev18 — validation and remaining work

Base: the supplied dev17 archive. Stable 0.1.5, startup/session code, packaging scripts, themes and artwork are not changed.

## Candidate changes

- Modular Dock position: `Dock/ModularEdge=default|top|bottom|left|right`. Default retains the panel position. Free Layout switches to a side column on drop at a lateral edge, and returns to a row when moved away. Per-screen saved state now includes the selected edge; older files infer the edge from geometry. Lateral struts are written only at exterior virtual-root edges; internal monitor seams do not receive a root-edge strut. Existing mixed-DPI coordinate limitations remain.
- System indicators, workspaces, task row, SNI items and XEmbed slot geometry adapt to vertical orientation. Larger free category modules can display multiple lanes. Category overflow uses its corresponding scrollbar. Popups are positioned towards the interior of the screen; their arrow and animation drawing still use the original top/bottom design. Vertical labels are icon-only with tooltips. Wide clock/text content or many tray/task items can exceed nominal module thickness or available screen length; small-screen packing needs validation and refinement.
- Horizontal single-row Magnifier remains; vertical and grid magnification is deliberately suspended, not removed from the user's saved settings. Genesis captures the module surface and its children and restores each window's original opacity. Native XEmbed child capture and actual XRender/OpenGL animation are not verified. Icon warming stops when hidden or empty and resumes on show.
- Complete Dock still uses its prior shared horizontal row. Panel + Dock still uses the previous extra category window. The requested unified Complete Dock architecture, Panel + Dock migration, side-aware Magnifier, real-session effects validation and per-module System/Systray magnification are not implemented in this candidate. Frost behavior is inherited from dev17, not revalidated. No changes to the dev17 XEmbed selection handover mechanism beyond the orientation property and slot layout.

## Checks performed

- `python3 tools/i18n.py check`: 965 texts, 11 translated catalogs, 0 problems (English source is the twelfth language). Added translations for Default; no native-speaker review.
- Shell syntax (`bash -n`) for dock-side-smoke, dock-modules-smoke and dock-tray-handover-smoke: passed.
- Native effect-policy model: built and passed (32 legacy combinations, 160 activation cases and Motion FX parameters). These tests do not exercise the Qt panel changes.
- Added lateral geometry and relocation assertions in the existing Qt geometry test, vertical/grid/reversion assertions in the existing category smoke test, and `x11-dock-side-smoke` (left/right/bottom strut and live module ID checks). Updated old geometry fixtures at the left edge to match the new four-edge semantics; no test removed. New GUI checks are not executed.
- CMake with BUILD_TESTING=ON failed before generation: missing xcb-cursor, xcb-randr, xcb-xinput, xcb-xkb. Qt6 development headers are absent as well. No complete build, ctest or Xvfb session run was possible here. Dev17's build and real-client handover limitations also remain.

## Before the next development step

Build on Essora with its Qt6 and native Qt6 6.4+; run full ctest. Check left/right Modular Dock, drag each module in Free Layout between four edges and the desktop, resizing, locks, restart, tray clients, hidden empty tasks, categories grid and overflow, popup positioning, task click/preview, light/dark themes, HiDPI and monitors. Switch all three desktop modes and verify the single tray owner. Test Genesis, Frost and horizontal Magnifier under both backends; complete remaining architecture/effect work only after the candidate is tested. This is an uncompiled development source, not a validated release.
