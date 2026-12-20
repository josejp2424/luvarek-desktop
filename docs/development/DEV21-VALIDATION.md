# LUVAREK 0.1.6-dev21 — Clean Complete Dock

Base: 0.1.6-dev20 source. Scope: remove the three internal QFrame vertical dividers from Complete Dock (system/categories, categories/tasks, tasks/tray). Keep the existing layout spacing, outer frame, theme palette and corner radius. Traditional panel user-configurable separators remain untouched. No changes to Modular/Free geometry, task cleanup, Genesis, other effects, wallpaper integration or session startup.

## Verification performed

- `cmake -P tests/dock-no-dividers.cmake`: PASS. This static regression guard is also registered in CTest; it checks the obsolete widgets are absent and the traditional panel separator is retained.
- Standalone C++20 model tests: factory geometry, effect policy, Nova physics, Genesis physics: PASS.
- `python3 tools/i18n.py check`: 965 texts, 11 translation catalogs, 0 problems (English is the source language).
- Full CMake configuration attempted: blocked by missing development modules xcb-cursor, xcb-randr, xcb-xinput and xcb-xkb. Qt6 development SDK is also unavailable. Full build, CTest and graphical session validation were not performed.

## Manual session checks

1. In Complete Dock confirm all three internal white divider lines are gone, while the outer frame and group spacing remain.
2. Switch Complete -> Modular -> Free -> Complete without restarting. Check category, task and tray controls remain functional.
3. In traditional Panel mode check that a user-added separator still works.
4. Recheck dev20 task cleanup and global theme wallpaper integration, and dev19 Genesis, in the real session. These features are carried forward unchanged, not newly validated here.

No new dependencies. Stable 0.1.5 unchanged. Source-only distribution.
