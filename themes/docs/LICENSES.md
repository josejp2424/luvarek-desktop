# License and attribution / Licencias y atribuciones

The native adaptations and collection tools are GPL-3.0-only (Essora Project, 2026). The full GPL v3 text is in `LICENSE`. Upstream license texts are preserved unmodified in `upstream/*/LICENSE`.

| Reference | Original author | Evidence / use |
|---|---|---|
| Aquarelle Dyno, Light, Left, Light Left (2.0) | kr0s (dejavue@outlook.com) | Original metadata declares GPLv3; repository LICENSE is GPL v3. The decoration SVG and rc files are retained as source references only. The native palettes are interpretations, not original application palettes. |
| Marge (1.0) | jomada (gicalucejo@gmail.com) | Repository LICENSE is GPL v3; its metadata declares GPL_V3. Original Marge.colors is retained; native colors are derived from it. |
| Ned (1.1) | jomada (gicalucejo@gmail.com) | Repository LICENSE is GPL v3; its metadata declares GPL_V3. Original Ned.colors is retained; native colors are derived from it. |
| Dark Teal Collection | Essora Project | New palette based on documented Essora/Luvarek colors. The older Dark Teal 1.1 archive was not supplied; no assets from it are included or claimed to be reproduced. |

Original input archives: `aquarelle-dyno-master.zip` (commit indicated in ZIP comment: 1ba3d30b24d9c680730cc77fb1d9e4a40bbfacd1), `marge-main.tar.gz`, `ned-main.tar.gz`. The original metadata files identify the authors and licenses of the decorations; the repository-level LICENSE is the evidence for the color-scheme files, which do not contain a separate license notice. Original authors retain copyright in their contributions. No endorsement is implied.

Other upstream components with metadata saying only LGPL (version not specified), third-party engine themes, wallpapers (some marked CC BY-SA 4.0), previews and third-party icon packs are not redistributed or used by the native themes. No Tokyo Night-SE icons are included. The original Aquarelle decoration SVG references are not installed as active assets; they are shipped in the corresponding source documentation only. GTK3: the 2.0.0 global themes ship no GTK CSS; luvarek-desktop (dev27+) generates it on apply from adw-gtk3 (LGPL-2.1-or-later, shipped and credited by luvarek-desktop) into the user's home. Neon-Luvarek and Neon-Marge (icon and cursor names) are luvarek-desktop's own artwork in resources/icons, credited there; the themes only name them.

Changes: Luvarek global-theme manifests (format 2: palette, window-button side taken from the upstream Aquarelle rc files, menu design, icon/cursor/notification names), preview images rendered by `luvarek-theme preview` (Essora Project, GPL-3.0-only), contrast adjustments and the generator. Since 3.0.0 (luvarek-desktop 0.1.0~dev32) the collection is part of the luvarek-desktop source and is installed by luvarek-artwork; the legacy 1.0.0 files and the luvarek-extra-themes package are gone. Nothing from other desktop environments is needed or used at runtime. Source and modification instructions are in this distribution.

## Rule for themes made with Luvarek

Themes created with Luvarek's own tools (Config → Global themes → Create, `luvarek-theme create`) are GPL-3.0-or-later, or GPL-3.0-only when derived from a GPL-3.0-only theme such as these. The Luvarek catalog accepts only GPL-3 themes with the full licence text and credits for what they are based on.
