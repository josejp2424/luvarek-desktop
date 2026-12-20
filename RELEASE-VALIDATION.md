# LUVAREK 0.1.7 — release validation

Source base: 0.1.6-dev22. This is a source-only release preparation for the existing X11/XLibre desktop. No Wayland backend was added.

## Checks performed

- Version consistency: VERSION, CMake project version, core fallback version, README and both project guides; Debian version ordering (0.1.7 is newer than 0.1.6-dev22).
- Nine independent C++20 tests compiled and ran successfully: factory dock geometry, effect policy, Nova physics, Genesis physics, Panorama, Flow, Dust, Elastic, and SMART decoding with synthetic data.
- Translation catalogs: 973 source texts, 11 translated languages, zero reported problems (English is the source language).
- Manual resources: 12 localized guides, seven chapters and six screenshots per guide.
- Artwork data: eight catalog global themes, six native decorations and the separate Essora artwork checks passed (including 126 SVG icons and reproducible GTK3 CSS). These checks do not establish redistribution rights.
- All 43 shell scripts passed Bash syntax checks.
- Static dock divider predicates from tests/dock-no-dividers.cmake passed; actual CMake script execution was not possible in the review environment.
- 63 explicit CMake source/resource paths checked; no paths missing.
- Repaired 42 dangling icon aliases with their existing sibling targets; all 52,489 internal symbolic links resolve. No compiled object files, shared libraries, DEB files, compiled Qt translations or Python bytecode included.

## Pending before marking this release fully validated

Full Qt6/CMake compilation, CTest integration, DEB generation, and a real X11/XLibre session could not be run in the review environment: CMake, the required X11/XCB/Polkit development libraries and Qt6 SDK are unavailable, and installing them requires privileges not provided here. The individual development validation reports remain in docs/development/ for historical context.

On an Essora or Debian/Devuan development system:

```sh
./dependencies.sh --check
./dependencies.sh --debian
./build.sh
```

Check the two resulting DEBs in output/ and run a live session. In particular, verify:
- Complete, Modular and Free layouts, four-edge modules, mode switching, tray icons, ending a running application's task entry and Genesis.
- Global theme selection via page Apply and main Apply/OK, wallpaper refresh in ROX-Filer2-Qt, and the first-login and existing-user behavior.
- Donation menu, QR scan, intended PayPal account and each cryptocurrency network/address, and text in all supported languages.
- Native compositor effect combinations and OpenGL/GLX on real hardware.

## Public redistribution

The original source includes artwork with incomplete provenance/permission notes. See LICENSES.md and the README redistribution note for Luvarek-Dark-Teal, essora-outline-teal, the official wallpaper and third-party imagery in screenshots. These resources have been preserved (not stripped or relicensed) for the project owner to verify before public redistribution. This archive has not been uploaded to GitHub.
