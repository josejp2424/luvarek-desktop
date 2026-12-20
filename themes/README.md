# Global themes of Luvarek (3.1.0)

The eight global themes that ship with luvarek-desktop, installed by the luvarek-artwork
package into /usr/share/luvarek/global-themes and listed in Config → Global themes:

| Theme | Based on | Icons and cursor |
|---|---|---|
| **Luvarek** (default) | User-exported luverak.luvarek-theme (ID `luvarek` since 0.1.6-dev7) | Luvarek-Dark-Teal / Luvarek-Essence-Forest |
| Marge | Marge 1.0 by jomada | Neon-Marge (white cursors) |
| Ned | Ned 1.1 by jomada | Neon-Luvarek |
| Aquarelle Dyno, Light, Left, Light Left | Aquarelle Dyno 2.0 by kr0s | Neon-Luvarek |
| Dark Teal Collection | Essora/Luvarek colours | Neon-Luvarek |

The collection is included in the desktop source and installed through `luvarek-artwork`.

**Luvarek is the default**: a user who has never chosen an appearance gets it at the first
login (luvarek-settingsd applies it once and writes `Appearance/DefaultTheme`); a user who
already has a theme keeps it.

**Neon-Marge** is Neon-Luvarek with Luvarek green replaced by Marge's accent (#1e9ab0),
and since 3.0.1 (dev33) with white cursors (#EDF1F6) instead of Neon-Luvarek's black ones:
and since dev34 with all the symbolic icons in #1e9ab0:
`python3 tools/neon-variant.py Neon-Marge "Neon Marge" "#1e9ab0" --symbolic "#EDF1F6" --cursors "#EDF1F6"` (from
the top of the source tree) writes resources/icons/Neon-Marge; ctest checks that it is up to
date. The same script makes other variants (a theme's Highlight colour, any cursor colour).

Changing a theme: edit `tools/generate.py` (palettes, buttons, decorations, descriptions,
`ICONS`, `TRANSLATIONS`) and run `python3 themes/tools/generate.py` (add
`--previews build/luvarek-theme` to render preview.png again; the official Luvarek theme
keeps the preview it was supplied with). `themes/tests/validate.py`
(also run by ctest, with luvarek-theme's own catalog check) must pass.

## Window decorations (3.1.0, luvarek-desktop 0.1.4-44)

Every global theme names a window decoration (`"decoration": {"style": "<id>"}`); Config →
Windows can choose another one. Six ship in `decorations/`, installed into
/usr/share/luvarek/decorations by luvarek-artwork:

| Decoration | Used by | Look |
|---|---|---|
| **Luvarek** | Luvarek (default) | thin chevrons, accent-coloured highlight on hover |
| Aquarelle | Aquarelle Dyno, Light | tile mosaic and soft band (after kr0s's frame), buttons on the left |
| Aquarelle Left | Aquarelle Dyno Left, Light Left | the same, with the mosaic beside the buttons |
| Marge | Marge | accent dots that open into buttons, title on the left, accent line |
| Ned | Ned | square engraved buttons, grip lines, title on the left |
| Dark Teal | Dark Teal Collection | outlined keys, accent hairline under the title |

A decoration is data only: `decoration.json`, SVG (or PNG) images, `LICENSE` and
`CREDITS.md`, in the spirit of Emerald themes. The full format is in
`core/decorations.hpp`; in short:

- `layout`: Emerald-style, `"CNX:T:"` or `":T:NXC"` (C close, X maximize, N minimize,
  T title). It gives the order of the buttons from the outermost one; the "buttons on the
  left" switch (or the global theme) chooses the side, and the order is mirrored on the
  other side so close stays outermost.
- `buttons`: `width` (16–48 px), `margin` (0–16 px) and one image per button: `close`,
  `maximize`, `minimize` and optionally `restore`. Each image is a strip of 3 square frames
  (normal, hover, pressed) or 6 (the same for active, then inactive windows).
- `title`: `align` (`center`/`left`), `weight` (`normal`/`medium`/`bold`), `outline`,
  `separator`, and optionally a `background` image drawn 3-slice (`slice: [left, right]`:
  those parts keep their aspect, the middle stretches; `mirror: false` keeps it unmirrored
  when the buttons change side).
- Colours: an SVG follows the desktop colours with KDE's `current-color-scheme` convention
  (`ColorScheme-Text`, `-Background`, `-Highlight`, `-HighlightedText`, `-NegativeText`
  classes with `fill="currentColor"`), so one decoration serves dark and light themes. QtSvg
  does not resolve `currentColor` inside gradient stops: use opacity steps.

The window manager draws the decoration itself, on the CPU, so it looks the same with the
XRender or OpenGL compositor and without any compositor. A missing or broken decoration
is reported in the session log and the built-in title bar is used. Decorations are
generated: edit `tools/decorations.py` and run `python3 themes/tools/decorations.py`;
`tests/validate.py` checks the files are up to date, GPL-3, valid strips and layouts.
A user decoration goes in ~/.local/share/luvarek/decorations/<id>/ (it shadows a system one
with the same id).

Credits and licences: docs/LICENSES.md, docs/AUTHORS.md and each theme's CREDITS.md;
the originals are in upstream/. The original collection retains its GPL-3.0 licenses. The official Luvarek theme has its own GPL-3.0-or-later declaration; its referenced artwork has pending verification documented in the top-level LICENSES.md.

## Official appearance

The default global theme is **Luvarek** (ID `luvarek`; `luverak` until 0.1.6-dev6), keeping the supplied menu layout and dimensions, with `Luvarek-Dark-Teal` icons, `Luvarek-Essence-Forest` cursors and `essora-outline-teal` GTK3. Existing appearance settings are preserved. The bundled wallpaper is a reference; ROX controls the actual wallpaper. Since 0.1.6-dev7 its selection (#146d80), link and disabled-text colours meet the catalog contrast of 4.5:1 (disabled text is intentionally dimmer). Users of the old ID are migrated once at login; old copies and archives with the ID `luverak` are neither listed nor installed, so they cannot hide the corrected palette.

In the compact menu, the wheel over the category tabs navigates categories; over the application grid it pages the current category only. The vertical application scrollbar and up/down controls move within that category.

### Optional fields in desktop 0.1.4-45

`title.inactive_background` is a second PNG/SVG with the same natural dimensions as `title.background`. `title.active_text` and `title.inactive_text` may be fixed `#rrggbb` caption colors. Optional `geometry` keys `title_height` (24–64), `border` (0–12), and `corner_radius` (0–30) are defaults applied when a decoration is selected in Config. The user may still change these values. Omit all these fields for the 0.1.4-44 behavior.
