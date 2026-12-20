# Luvarek Essence Cursor 1.0.0
Essora Project — Freedom to Create. Freedom to Explore.

Original SVG-derived Xcursor theme. Twelve variants, eight nominal sizes (16–96 px), animated wait/progress, standard X11 and CSS cursor aliases. SVG geometry is in `src/generate.py`; it emits premultiplied ARGB Xcursor files directly, without xcursorgen.

## Build (Debian / Devuan / Essora)
Install `build-essential cmake python3-cairosvg python3-pil dpkg-dev` and either the Essora Qt6 SDK at `/opt/essora/qt6` or `qt6-base-dev qt6-svg-dev`. Run `./build.sh` to build the complete package (themes and C++/Qt6 manager). Run `./build.sh --themes-only` to build the architecture-independent cursor-only package. Output is in `dist/`. The packages conflict because they install the same themes. Install one, not both.

## Use
Select an installed theme in the existing desktop cursor settings, or launch `luvarek-cursor-manager` from Settings. The manager writes user-local default cursor theme indexes, GTK3/GTK4 settings, an X resource update and its own preferences. Custom colors are generated locally, without root. Some applications and window managers cache cursor themes: restart affected applications or log out and back in. Existing Luvarek configuration may override these generic settings; integration into luvarek-config requires its source/API and is not included here. The manager requires a graphical X11 session for xrdb. Wayland compositor-specific settings are not implemented.

## License
GPL-3.0-or-later. Original programmatically drawn vector paths, inspired by the approved visual concept; no Bibata files are bundled. The visual appearance is an approximation of the concept, not extracted artwork.
