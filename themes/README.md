# Global themes of Luvarek (3.0.1)

The eight global themes that ship with luvarek-desktop, installed by the luvarek-artwork
package into /usr/share/luvarek/global-themes and listed in Config → Global themes:

| Theme | Based on | Icons and cursor |
|---|---|---|
| **Luvarek** (default) | User-exported luverak.luvarek-theme | Luvarek-Dark-Teal / Neon-Marge |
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

Changing a theme: edit `tools/generate.py` (palettes, buttons, descriptions, `ICONS`,
`TRANSLATIONS`) and run `python3 themes/tools/generate.py` (add
`--previews build/luvarek-theme` to render preview.png again). `themes/tests/validate.py`
(also run by ctest, with luvarek-theme's own catalog check) must pass.

Credits and licences: docs/LICENSES.md, docs/AUTHORS.md and each theme's CREDITS.md;
the originals are in upstream/. The original collection retains its GPL-3.0 licenses. The official Luvarek theme has its own GPL-3.0-or-later declaration; its referenced artwork has pending verification documented in the top-level LICENSES.md.

## Official appearance

The default global theme is **Luvarek** (ID `luverak`), preserving the supplied palette, menu layout and dimensions, with `Luvarek-Dark-Teal` icons, `Neon-Marge` cursors and `essora-outline-teal` GTK3. Existing appearance settings are preserved. The bundled wallpaper is a reference; ROX controls the actual wallpaper. The white selection text on teal is preserved as supplied and has lower contrast than the catalog target of 4.5:1.

In the compact menu, the wheel over the category tabs navigates categories; over the application grid it pages the current category only. The vertical application scrollbar and up/down controls move within that category.
