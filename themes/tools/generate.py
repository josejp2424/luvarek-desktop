#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Essora Project, 2026. Native theme adaptations; see docs/LICENSES.md.
#
# 3.0.1 (luvarek-desktop 0.1.0~dev33): Marge also uses Neon-Marge's cursors (white, #EDF1F6).
# 3.1.0 (luvarek-desktop 0.1.4-44): every theme names its window decoration
# ("decoration": {"style": …}), from themes/decorations (themes/tools/decorations.py).
# 3.0.0 (luvarek-desktop 0.1.0~dev32): the themes are part of luvarek-desktop's source
# (themes/) and are installed by its luvarek-artwork package; the legacy 1.0.0 files and the
# separate luvarek-extra-themes package are gone. Marge, the default theme, uses Neon-Marge
# icons (Neon-Luvarek recoloured with Marge's accent, see tools/neon-variant.py).
# 2.0.0: every theme is a Luvarek global theme (format 2):
#   global-themes/<id>/{theme.json, LICENSE, CREDITS.md, preview.png}
# 2.0.3: Spanish descriptions in "translations".
# The GTK3 theme is not written here: Luvarek generates it from the colours with adw-gtk3
# when the theme is applied.
#
#   python3 themes/tools/generate.py                       # regenerate, keep preview.png files
#   python3 themes/tools/generate.py --previews luvarek-theme   # also render preview.png
from pathlib import Path
import argparse, configparser, json, os, shutil, subprocess, tempfile

ROOT = Path(__file__).resolve().parents[1]
GLOBAL = ROOT / 'global-themes'
OFFICIAL = 'luvarek'  # the supplied official theme: never regenerated or deleted (ID luverak until 0.1.6-dev6)
VERSION = (ROOT / 'VERSION').read_text().strip()


def rgb(s):
    return tuple(int(s[i:i + 2], 16) for i in (1, 3, 5)) if isinstance(s, str) else s


def hexcol(t): return '#' + ''.join(f'{v:02x}' for v in t)
def mix(a, b, t): return hexcol(tuple(round(x * (1 - t) + y * t) for x, y in zip(rgb(a), rgb(b))))


def lum(c):
    v = [x / 255 for x in rgb(c)]
    return sum(w * (x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4) for w, x in zip((.2126, .7152, .0722), v))


def contrast(a, b):
    x, y = sorted((lum(a), lum(b)))
    return (y + .05) / (x + .05)


def best(bg): return max(('#101318', '#ffffff'), key=lambda x: contrast(bg, x))
def write(p, s): p.parent.mkdir(parents=True, exist_ok=True); p.write_text(s, encoding='utf-8')
def jwrite(p, o): write(p, json.dumps(o, ensure_ascii=False, indent=2) + '\n')


def colors_file(n):
    c = configparser.ConfigParser(interpolation=None)
    c.read(ROOT / 'upstream' / n.lower() / (n + '.colors'))
    def get(section, key): return hexcol(tuple(map(int, c['Colors:' + section][key].split(','))))
    return dict(window=get('Window', 'BackgroundNormal'), fg=get('Window', 'ForegroundNormal'), base=get('View', 'BackgroundNormal'),
                text=get('View', 'ForegroundNormal'), button=get('Button', 'BackgroundNormal'), buttontext=get('Button', 'ForegroundNormal'),
                accent=get('Selection', 'BackgroundNormal'), selected=get('Selection', 'ForegroundNormal'), tip=get('Tooltip', 'BackgroundNormal'),
                tiptext=get('Tooltip', 'ForegroundNormal'), link=get('View', 'ForegroundLink'), visited=get('View', 'ForegroundVisited'))


dark = dict(window='#27292b', fg='#fcfcfc', base='#20262e', text='#fcfcfc', button='#1f3448', buttontext='#fcfcfc', accent='#3d678d',
            selected='#ffffff', tip='#1f3448', tiptext='#fcfcfc', link='#8fc9f3', visited='#c3a7e4')
light = dict(window='#eff0f1', fg='#1e1e1e', base='#ffffff', text='#1e1e1e', button='#e1e6ec', buttontext='#1e1e1e', accent='#3d678d',
             selected='#ffffff', tip='#e1e6ec', tiptext='#1e1e1e', link='#285b81', visited='#664787')
teal = dict(window='#112333', fg='#c8dbec', base='#0e1b28', text='#c8dbec', button='#13324d', buttontext='#c8dbec', accent='#1f7a52',
            selected='#ffffff', tip='#13324d', tiptext='#c8dbec', link='#8bcfb0', visited='#c7addf')

AQUARELLE = dict(name='Aquarelle Dyno', author='kr0s', license='GPL-3.0-only')
JOMADA = 'jomada'
# Window buttons: every Aquarelle Dyno rc (upstream/aquarelle/*/*rc) declares LeftButtons=XIA,
# RightButtons= — the four variants put close/minimize/maximize on the left. Since 3.1.0 the
# "Left" variants differ from the plain ones in their decoration, as in the originals' frame
# artwork: Aquarelle Left has the tile mosaic beside the buttons.
# Marge, Ned and Dark Teal keep the Luvarek default (right).
items = [
    # id, display name, palette, dark, buttons, decoration, based_on, description
    ('aquarelle-dyno', 'Aquarelle Dyno', dark, True, 'left', 'aquarelle', dict(AQUARELLE, name='Aquarelle Dyno 2.0'),
     'Dark colours and the Aquarelle decoration inspired by Aquarelle Dyno; buttons on the left as in the original.'),
    ('aquarelle-dyno-light', 'Aquarelle Dyno Light', light, False, 'left', 'aquarelle', dict(AQUARELLE, name='Aquarelle Dyno Light 2.0'),
     'Light colours and the Aquarelle decoration inspired by Aquarelle Dyno Light; buttons on the left as in the original.'),
    ('aquarelle-dyno-left', 'Aquarelle Dyno Left', dark, True, 'left', 'aquarelle-left', dict(AQUARELLE, name='Aquarelle Dyno Left 2.0'),
     'Same colours as Aquarelle Dyno, with the tile mosaic beside the buttons, as in the original Left frame.'),
    ('aquarelle-dyno-light-left', 'Aquarelle Dyno Light Left', light, False, 'left', 'aquarelle-left', dict(AQUARELLE, name='Aquarelle Dyno Light Left 2.0'),
     'Same colours as Aquarelle Dyno Light, with the tile mosaic beside the buttons, as in the original Left frame.'),
    ('marge', 'Marge', colors_file('Marge'), True, 'right', 'marge', dict(name='Marge 1.0', author=JOMADA, license='GPL-3.0-only'),
     "Colours derived from the original Marge.colors by jomada, with Neon icons in Marge's colour and accent-dot window buttons."),
    ('ned', 'Ned', colors_file('Ned'), True, 'right', 'ned', dict(name='Ned 1.1', author=JOMADA, license='GPL-3.0-only'),
     'Colours derived from the original Ned.colors by jomada, with square engraved window buttons.'),
    ('dark-teal-collection', 'Dark Teal Collection', teal, True, 'right', 'dark-teal', {},
     'Dark teal palette of the Essora/Luvarek documentation; a new adaptation, not the older Dark Teal 1.1.'),
]


# 2.0.3: translations in theme.json. Proper names stay as they are;
# only the descriptions are translated. Luvarek picks es for es_AR, es_ES… and English otherwise.
TRANSLATIONS = {
    'es': {
        'aquarelle-dyno': 'Colores oscuros y la decoración Aquarelle inspirados en Aquarelle Dyno; botones a la izquierda como en el original.',
        'aquarelle-dyno-light': 'Colores claros y la decoración Aquarelle inspirados en Aquarelle Dyno Light; botones a la izquierda como en el original.',
        'aquarelle-dyno-left': 'Los mismos colores que Aquarelle Dyno, con el mosaico junto a los botones, como en el marco Left original.',
        'aquarelle-dyno-light-left': 'Los mismos colores que Aquarelle Dyno Light, con el mosaico junto a los botones, como en el marco Left original.',
        'marge': 'Colores derivados del Marge.colors original de jomada, con los íconos Neon en el color de Marge y botones de ventana con puntos de acento.',
        'ned': 'Colores derivados del Ned.colors original de jomada, con botones de ventana cuadrados y grabados.',
        'dark-teal-collection': 'Paleta verde azulado oscuro de la documentación de Essora/Luvarek; una adaptación nueva, no el Dark Teal 1.1 anterior.',
    },
}


def roles(p, is_dark):
    w, f, b, t, bt, bf, a, s, tip, tipfg, link, visited = (p[k] for k in (
        'window', 'fg', 'base', 'text', 'button', 'buttontext', 'accent', 'selected', 'tip', 'tiptext', 'link', 'visited'))
    # Preserve the accent hue; correct inaccessible selected text when necessary.
    if contrast(a, s) < 4.5: s = best(a)
    if contrast(a, s) < 4.5: s = '#000000' if contrast(a, '#000000') > contrast(a, '#ffffff') else '#ffffff'
    if contrast(link, b) < 4.5: link = mix(link, t, .55)
    if contrast(visited, b) < 4.5: visited = mix(visited, t, .55)
    edge = mix(w, f, .27); muted = mix(w, f, .55); disabled = mix(w, f, .40); alt = mix(b, t, .05); high = mix(w, f, .17)
    return dict(Window=w, WindowText=f, Base=b, AlternateBase=alt, Text=t, Button=bt, ButtonText=bf, Highlight=a, HighlightedText=s,
                ToolTipBase=tip, ToolTipText=tipfg, Link=link, LinkVisited=visited, BrightText='#ffffff' if is_dark else '#a52132',
                Light=mix(w, f, .22), Midlight=high, Mid=edge, Dark=mix(w, '#000000', .30), Shadow=mix(w, '#000000', .65),
                PlaceholderText=muted, DisabledText=disabled)


def menu(name, r):
    return dict(name=name, layout={'mode': 'luvarek-outline'},
                window={'width': 544, 'height': 512, 'icon_size': 42, 'hide_header': True, 'hide_favorites': False, 'search_bar_position': 'top'},
                colors={'use_gtk_theme': False, 'background': r['Window'], 'categories_background': r['Button'], 'text_normal': r['WindowText'],
                        'button_normal_background': r['Button'], 'button_text': r['ButtonText'], 'selected_background': r['Highlight'],
                        'selected_text': r['HighlightedText'], 'background_opacity': 1.0})


# Icon theme of each global theme (Neon-Luvarek unless named here).
ICONS = {'marge': 'Neon-Marge'}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--previews', metavar='LUVAREK_THEME', help='luvarek-theme binary used to render preview.png')
    args = ap.parse_args()
    keep = {}
    for p in GLOBAL.glob('*/preview.png'):  # previews are generated artwork: keep them unless re-rendered
        keep[p.parent.name] = p.read_bytes()
    if GLOBAL.exists():
        for folder in GLOBAL.iterdir():
            if folder.is_dir() and folder.name != OFFICIAL:
                shutil.rmtree(folder)
    gpl = (ROOT / 'LICENSE').read_text(encoding='utf-8')
    for ident, name, source, is_dark, buttons, style, based_on, description in items:
        r = roles(dict(source), is_dark)
        d = GLOBAL / ident
        theme = dict(format=2, id=ident, name=name, version=VERSION, author='Essora Project', license='GPL-3.0-only',
                     description=description, colors=r, decoration={'buttons': buttons, 'style': style}, menu=menu(name, r),
                     icons=ICONS.get(ident, 'Neon-Luvarek'), cursor=ICONS.get(ident, 'Neon-Luvarek'), notifications='luvarek')
        if based_on: theme['based_on'] = based_on
        tr = {lang: {'description': texts[ident]} for lang, texts in TRANSLATIONS.items() if ident in texts}
        if tr: theme['translations'] = tr
        jwrite(d / 'theme.json', theme)
        write(d / 'LICENSE', gpl)
        original = based_on.get('name', 'Essora/Luvarek documented colours') if based_on else 'Essora/Luvarek documented colours'
        author = based_on.get('author', 'Essora Project') if based_on else 'Essora Project'
        write(d / 'CREDITS.md', f'# {name}\n\nOriginal reference: {original} — {author}.\n'
                                f'Luvarek global theme (colours, menu, window decoration): Essora Project, 2026.\n'
                                f'GPL-3.0-only for this adaptation; see LICENSE and the collection docs/LICENSES.md.\n'
                                + ('The original Left variant differs from the plain one only in frame artwork; here it uses the\n'
                                   'Aquarelle Left decoration (themes/decorations/aquarelle-left).\n'
                                   if ident.endswith('-left') else '')
                                + ('New adaptation based on the documented colors, not the previous Dark Teal 1.1 source.\n'
                                   if ident == 'dark-teal-collection' else ''))
        if ident in keep: (d / 'preview.png').write_bytes(keep[ident])
        print(ident, f'selection contrast {contrast(r["Highlight"], r["HighlightedText"]):.2f}:1')
    if args.previews:
        with tempfile.TemporaryDirectory() as home:
            env = dict(os.environ, LUVAREK_DECORATIONS_DIR=str(ROOT / 'decorations'), HOME=home, XDG_CONFIG_HOME=home + '/.config', XDG_DATA_HOME=home + '/.local/share',
                       XDG_RUNTIME_DIR=home, QT_QPA_PLATFORM=os.environ.get('QT_QPA_PLATFORM', 'offscreen'))
            for d in sorted(GLOBAL.iterdir()):
                if d.name == OFFICIAL:
                    continue  # the official theme keeps the preview it was supplied with
                subprocess.run([args.previews, 'preview', str(d), str(d / 'preview.png')], check=True, env=env,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                print('preview', d.name)


if __name__ == '__main__':
    main()
