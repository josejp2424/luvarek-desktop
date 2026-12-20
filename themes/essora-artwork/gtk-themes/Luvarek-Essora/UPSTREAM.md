# adw-gtk3 in Luvarek

Upstream: https://github.com/lassekongo83/adw-gtk3
Version: 6.5, commit 47922ed96562c002696ad2d2d80383f2ad30dc93 (2026-05-07)
License: GNU LGPL 2.1 or later (`LICENSE`, unmodified)

What is here, unmodified: `LICENSE`, `README.md`, `version`, `src/sass/` (the
complete SCSS source), `src/assets/` and `src/index.theme.in`.

`gtk-dark.css` is the upstream dark variant compiled from that source with
Dart Sass 1.108.2, exactly as upstream's meson build does:

    sass --no-source-map src/sass/gtk-dark.scss gtk-dark.css

dev27 adds the light variant, compiled the same way, for light global themes:

    sass --no-source-map src/sass/gtk.scss gtk-light.css

It is kept precompiled because Dart Sass is not packaged in Debian/Devuan and
`sassc` (libsass) does not understand the `@use` module syntax adw-gtk3 uses.

## What Luvarek changes

Nothing in this directory. At build time `luvarek-gtk-theme-gen`
(`tools/gtkthemegen.cpp`) reads `gtk-dark.css` and replaces the values of 21
`@define-color` named colours (window, view, header bar, sidebar, dialog,
popover, thumbnail and accent colours) with values derived from the Luvarek
colour schemes in `core/colorschemes.cpp`, the same values the Qt palettes use.
Every other rule stays as upstream wrote it. The build fails if a future
adw-gtk3 stops defining one of those colours.

Output: `Luvarek-Steel-Green` and `Luvarek-Outline` (GTK3 only), installed by
the `luvarek-artwork` package with `assets/` and `LICENSE.adw-gtk3`.

## Updating adw-gtk3

1. Replace `src/`, `LICENSE`, `README.md` and `version` with the new release.
2. Recompile `gtk-dark.css` with the command above.
3. Rebuild Luvarek; run `ctest -R gtk` and look at `gtk3-widget-factory` with
   `GTK_THEME=Luvarek-Outline`.
4. Update the version and commit in this file, `LICENSES.md` and
   `packaging/artwork-copyright`.

## Global themes (dev27)

`gtk-dark.css`, `gtk-light.css`, `assets/` and `LICENSE` are also installed in
`/usr/share/luvarek/adw-gtk3`. When a global theme is applied, Luvarek does the
same colour replacement at run time (dark or light base, by the luminance of
the theme's window colour) and writes the result to
`~/.local/share/themes/Luvarek-<Name>/gtk-3.0/`, with `assets` as a link to the
installed folder. `LUVAREK_ADW_GTK3_DIR` overrides the folder (tests, source tree).
