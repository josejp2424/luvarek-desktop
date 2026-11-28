# LUVAREK — licenses and credits

License record for 0.1.2 (November 2026). This file is installed as
`/usr/share/luvarek/LICENSES.md`, `/usr/share/doc/luvarek-desktop/LICENSES.md`
and `/usr/share/doc/luvarek-artwork/LICENSES.md`.

This is a record of where every third-party part comes from and under which
terms it is distributed. It is not legal advice.

## Luvarek itself

All Luvarek source code (C++, CMake, shell scripts) is new code by Essora
Project, licensed **GPL-3.0-or-later**. Every source file carries an
`SPDX-License-Identifier: GPL-3.0-or-later` header; the full text is in
`LICENSE`.

## What each package contains

| Package | Architecture | Contents |
|---|---|---|
| `luvarek-desktop` | amd64/arm64… | All programs, the Qt style plugin, Qt palettes, menu data and presets, documentation of the parts below marked *desktop* |
| `luvarek-artwork` | all | Neon-Luvarek icon and cursor theme, Neon-Marge icons, GTK3 themes Luvarek-Steel-Green and Luvarek-Outline, the seven global themes (dev32) |

`luvarek-desktop` recommends `luvarek-artwork`; `luvarek-artwork` recommends
`papirus-icon-theme` and `librsvg2-common`. ROX-Filer2-Qt is a separate
project and package with its own license.

## Third-party parts

### Neon-Luvarek icon and cursor theme — *artwork*

- **Upstream:** Neon Icon Theme by Akrata (Akr4ta),
  <https://github.com/Akr4ta/neon-icon-theme>, variant `neon`.
- **License:** GNU GPL version 3. Upstream `LICENSE`, `AUTHORS` and
  `README.md` are installed unchanged in `/usr/share/icons/Neon-Luvarek/`.
- **Neon is itself a combination of:**

  | Theme | Author | License | Source of the license information |
  |---|---|---|---|
  | BeautyLine (most icons) | sajjad606 | GPL-3.0 | KDE Store listing |
  | Candy (some application icons) | EliverLara | GPL-3.0 | upstream repository |
  | Sweet folders (folders) | EliverLara | GPL-3.0 | distribution packaging (Gentoo) |
  | Tela (symbolic icons) | vinceliuice | GPL-3.0 | upstream repository |

  The upstream README credits Breeze for the cursors while its AUTHORS file
  credits Sweet. This inconsistency is upstream; the cursors are distributed
  unchanged, as part of Neon, under the GPL-3.0.
- **Modified by Essora Project (2026)** — the GPL-3.0 section 5(a) notice is
  in `/usr/share/icons/Neon-Luvarek/LUVAREK-NOTES.txt`:
  - 13 colour folder icons in `scalable/places` recoloured from `#7287fd`
    to `#A1C124`;
  - 27 icons in `symbolic/places` edited and re-saved with Inkscape 1.4,
    green colours `#A1C124` and `#7a9900`;
  - 3 new home/trash icons and 6 aliases to them;
  - 26 broken aliases repaired, 132 dangling aliases removed (details in
    `LUVAREK-ALIASES.tsv`);
  - `index.theme`: renamed "Neon Luvarek", nonexistent directories removed.
- **Coverage:** colour icons for applications, devices, file types and folders;
  symbolic icons for actions and status. Colour action/status icons are
  inherited from Papirus (`Inherits=Papirus-Dark,Papirus,…`), which is why
  `papirus-icon-theme` (GPL-3.0, Debian/Devuan main) is recommended.

### GTK3 themes Luvarek-Steel-Green and Luvarek-Outline — *artwork*

- **Upstream:** adw-gtk3 by Lassekongo83 and contributors, an unofficial GTK3
  port of the libadwaita (GNOME) stylesheet,
  <https://github.com/lassekongo83/adw-gtk3>, version 6.5, commit
  `47922ed96562c002696ad2d2d80383f2ad30dc93`.
- **License:** GNU **LGPL-2.1-or-later**. The full text is installed as
  `LICENSE.adw-gtk3` in each theme directory and is in
  `third_party/adw-gtk3/LICENSE` of the source tree.
- **Source:** the complete SCSS source, the assets and upstream's README are
  in `third_party/adw-gtk3/` unmodified. `gtk-dark.css` there is upstream's
  dark variant compiled with Dart Sass 1.108.2 by the upstream command.
- **Modified by Essora Project (2026):** at build time
  `luvarek-gtk-theme-gen` (`tools/gtkthemegen.cpp`, GPL-3.0-or-later) replaces
  the values of 21 `@define-color` named colours with colours derived from the
  Luvarek colour schemes (`core/colorschemes.cpp`), the same values as the Qt
  palettes. No other rule is changed; the `assets/` directory is unmodified.
  Details: `third_party/adw-gtk3/LUVAREK-NOTES.md`.
- The generated stylesheets remain under the LGPL-2.1-or-later. Only CSS and
  images are installed; nothing is linked into Luvarek programs.

### Steel Green palette — *desktop*

- Colours taken from the essora-steel-green theme (`gtk-2.0/gtkrc`,
  "VALYRIAN-Alloy-Steel"). Its Openbox theme credits rtl88 (2026), inspired
  by Arc by horst3180, **GPL-3.0-or-later**.
- The Qt implementation is new Luvarek code. No GTK assets are imported.
  Credits: `/usr/share/luvarek/themes/steel-green-credits.txt`.

### GTK settings integration — *desktop*

- Configuration behaviour ported from Essora Appearance 1.0.10
  (**GPL-3.0-or-later**), which follows the formats of Puppy Linux ptheme
  scripts (GPL). Original credits in
  `/usr/share/luvarek/themes/essora-appearance-credits/`. No GTK code is
  built or linked.

### Polkit agent — *desktop*

- `luvarek-polkit` is new Qt6 code (GPL-3.0-or-later) using the official
  libpolkit-agent API.
- `polkit/legacy-credits/` keeps EssoraPolkit source excerpts as reference
  only; they are **not compiled**. EssoraPolkit is a fork of lxpolkit by PCMan
  and the LXDE team, licensed **GPL-2.0-or-later**. Installed in
  `/usr/share/doc/luvarek-polkit/legacy/`.
- Note: the notices say GPL-2.0-or-later while the bundled `COPYING` contains
  the GPL version 3 text. This is permitted by "or later", but adding the
  GPL-2 text next to it would make the record complete.

### Menu data — *desktop*

- The original JSON presets 01–15, `defaults/`, the XDG `.menu` and
  `.directory` files, icon assets, translations and example XML are carried
  from Essora Fluxbox2-Qt 0.1.22, with their original PyMenu licensing notice,
  **GPL-3.0** (`COPYING.PYMENU`). Presets 16 and 18 are new Luvarek files.
- `reference/luvarek-outline.webp` is a design reference supplied by Essora
  Project.

### Ideas without copied code

- The desktop widget follows the *approach* of JWM Essora Desklet 2.4.7; no
  GTK/Cairo code was copied.
- The Picom profile reuses configuration values from the Fluxbox2-Essora
  script `fluxbox2-gtk-picom`.
- The logout background is a vector drawing made for Luvarek.

## Removed in 0.1.0-dev22

- **Tokyo Night-SE icon theme** (ljmill,
  <https://github.com/ljmill/tokyo-night-icons>). It derives from Papirus
  (GPL-3.0); its `index.theme` and release notes say so. The repository does
  not include any license file or statement, so the terms of the author's own
  changes were never written down. It also weighed 112 MB and has not been
  updated since 2022. Saved selections of `Luvarek-Tokyo-Night` as icon theme
  now resolve to `Neon-Luvarek`.
- **Plasma-Tokyo-Night SVGZ icon sheets** (`tokyo-night/upstream-icons`,
  GPL-3.0). Unused since dev18-fix1, kept only as reference; removed to keep
  the source tree small.

## Removed in 0.1.0-dev24

Tokyo Night is gone from Luvarek entirely, so no part of it needs to be
licensed or maintained any more:

- **Luvarek Tokyo Night Qt palette** and the `Luvarek-Tokyo-Night` Qt style
  key (palette adapted from Plasma-Tokyo-Night by Jayy-Dev, GPL-3.0), with the
  original colour file, metadata and README that were installed in
  `/usr/share/luvarek/themes/tokyo-night/`.
- **Luvarek-Tokyo-Night GTK3 theme** (Essora Project, GPL-3.0). It only
  recoloured a few widgets over GTK's built-in Adwaita, which is why GTK
  applications showed grey Adwaita areas next to the Tokyo colours.
- **Menu preset** `17-luvarek-tokyo-night.json`.

Saved settings migrate on their own: the Qt theme `tokyo-night` becomes
`outline`, the GTK theme `Luvarek-Tokyo-Night` becomes `Luvarek-Outline`, and
the menu preset falls back to `16-luvarek-outline.json`.

## Added in 0.1.0-dev25

- **Clock calendar and news** (`core/news.cpp`, `core/newsfeeds.hpp`,
  `panel/clockpopup.cpp`, `panel/newstext.cpp`): ported from *Google News ·
  Essora* by josejp2424 (Essora Project), the same author as Luvarek, and
  included under Luvarek's **GPL-3.0-or-later**. The feed table is a list of
  public Google News RSS addresses. Headlines are fetched from news.google.com
  at run time and are not part of Luvarek; their copyright belongs to their
  publishers.

## Added in 0.1.0-dev26

- **Menu icons** (`resources/icons-menu/*.png`, installed in
  `/usr/share/luvarek/icons-menu`): provided by josejp2424 (Essora Project) for
  Luvarek, part of `luvarek-desktop`.
- `luvarek-settingsd`, `luvarek-screenshot` and the notification themes are new
  Luvarek code (GPL-3.0-or-later). The screen is locked by external lockers
  (xsecurelock, i3lock, slock) and xss-lock, which are separate packages under
  their own licences; nothing of them is copied into Luvarek.

## Added in 0.1.0-dev27

- **Global themes** (`core/globaltheme.cpp`, `config/globalthemespage.cpp`,
  `tools/luvarek-theme.cpp`): new Luvarek code, GPL-3.0-or-later.
- **adw-gtk3 at run time**: `gtk-dark.css`, `gtk-light.css` (compiled from the
  vendored SCSS, see `third_party/adw-gtk3/LUVAREK-NOTES.md`), its `assets/`
  and its `LICENSE` are installed in `/usr/share/luvarek/adw-gtk3`
  (**LGPL-2.1-or-later**, unchanged). When a global theme is applied, Luvarek
  writes a recoloured copy into the user's `~/.local/share/themes`, as it does
  for the built-in themes.
- `/usr/share/luvarek/LICENSE.GPL-3` is Luvarek's own `LICENSE`, copied into
  every theme created with Luvarek when `/usr/share/common-licenses/GPL-3` is
  missing.
- **Licence of themes made with Luvarek:** GPL-3.0-or-later, or GPL-3.0-only
  when derived from a GPL-3.0-only theme. A theme's `based_on` records the
  original name, author and licence. Themes from other places keep their own
  licence; Luvarek never relicenses them.

## Included in 0.1.1

- `translations/luvarek_*.ts` (11 languages), `core/i18n.*`, `tools/i18n.py`: new Luvarek
  work, GPL-3.0-or-later. The translations that were already in the code (menu, logout,
  launcher labels, run dialog) moved there unchanged. Nothing new third-party.

## Added in 0.1.0-dev34

- `resources/icons/Neon-Luvarek/symbolic`: Neon's symbolic icons (Akrata, GPL-3.0) recoloured
  to #EDF1F6; `resources/icons/Neon-Marge/symbolic`: the same in #1e9ab0, made by
  `tools/neon-variant.py`. GPL-3.0, modification notices in each theme's LUVAREK-NOTES.txt.
  Nothing new third-party.

## Added in 0.1.0-dev33

- `resources/icons/Neon-Marge/cursors`: Neon-Luvarek's cursors (from Neon Icon Theme by
  Akrata, GPL-3.0) made light by `tools/xcursor-light.py`; GPL-3.0, modification notice in
  Neon-Marge's LUVAREK-NOTES.txt.
- `tools/xcursor-light.py`: new Luvarek code, GPL-3.0-or-later.

## Added in 0.1.0-dev32

- `themes/`: the global themes formerly packaged as luvarek-extra-themes (Essora Project,
  GPL-3.0-only), derived from Marge 1.0 and Ned 1.1 by jomada and referencing Aquarelle
  Dyno 2.0 by kr0s (all GPL-3). Credits: themes/docs/LICENSES.md, themes/docs/AUTHORS.md,
  each theme's CREDITS.md; originals in themes/upstream.
- `resources/icons/Neon-Marge`: 43 icons of Neon-Luvarek (itself derived from Neon Icon
  Theme by Akrata, GPL-3.0) recoloured by `tools/neon-variant.py`; GPL-3.0, modification
  notice in its LUVAREK-NOTES.txt.
- The default-theme code (`core/globaltheme.cpp`): new Luvarek code, GPL-3.0-or-later.

## Added in 0.1.0-dev31

- The panel's edit mode and its new pieces (`panel/paneledit.cpp`) and the pieces' layout
  (`core/panelsettings.hpp`): new Luvarek code, GPL-3.0-or-later. Nothing third-party added.

## Added in 0.1.0-dev30

- Window pictures (`core/thumbnails.cpp`), media players (`core/mpris.cpp`), task previews
  (`panel/taskpreview.cpp`), the overview (`panel/overview.cpp`) and Super taps
  (`wm/engine.cpp`): new Luvarek code, GPL-3.0-or-later. They use the X server's Composite,
  Render and XInput 2 extensions through libxcb (MIT/X11), linked, nothing copied. MPRIS is
  a freedesktop.org D-Bus interface specification; no player code is used.

## Added in 0.1.0-dev29

- Shortcuts (`core/shortcuts.cpp`, `config/shortcutspage.cpp`), clipboard history
  (`core/cliphistory.cpp`, `panel/clipboardapplet.cpp`), notifications in the clock
  (`panel/notificationlist.cpp`), night light (`core/display.cpp`, `settingsd/main.cpp`)
  and theme translations (`core/globaltheme.cpp`): new Luvarek code, GPL-3.0-or-later.
  The colour-temperature curve is a published approximation of black-body colours
  (Tanner Helland's fit), reimplemented from its description; no code copied.

## Added in 0.1.0-dev28

- Screens (`core/display.cpp`, `config/displayspage.cpp`), launcher (`run/launcher.cpp`,
  `run/main.cpp`), window tiling and live frames (`wm/engine.cpp`): new Luvarek code,
  GPL-3.0-or-later. `xrandr` and `xrdb` (x11-xserver-utils, MIT/X11) are run as
  separate programs; nothing of them is copied.

## Official theme supplied by Essora Project

`themes/global-themes/luverak` retains the supplied GPL-3.0-or-later declaration, full licence and upstream credit. Its `based_on` attribution says Adwaita / PapirusDevelopmentTeam / gpl3; that claim has not been independently verified. The associated wallpaper rights are not documented. `resources/icons/Luvarek-Dark-Teal` and `resources/gtk-themes/essora-outline-teal` were supplied separately; no complete upstream licence or attribution file was found in either archive. GTK CSS references the Arc theme resource path. These assets are included for the project owner’s local testing; confirm the upstream sources, permissions, notices and any corresponding-source obligations before distributing this build publicly. Existing third-party licence files are unchanged.
