#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Window decorations that ship with luvarek-desktop (0.1.4-44).

Writes themes/decorations/<id>/ (decoration.json, the SVG images, LICENSE, CREDITS.md).
The images follow the desktop colours through KDE's "current-color-scheme" convention, so
one decoration serves dark and light themes; the colours written in the <style> element
are only those of a standalone preview (the official Luvarek theme).

  python3 themes/tools/decorations.py                # writes themes/decorations
  python3 themes/tools/decorations.py --output DIR   # elsewhere (validate.py checks it is up to date)

Button images are strips of 6 square frames, 32×32 units each: active normal, hover,
pressed, then inactive normal, hover, pressed. See core/decorations.hpp for the format.
"""
from pathlib import Path
import argparse
import json
import shutil

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'decorations'
F = 32  # frame size in SVG units
STYLE = ('<style type="text/css" id="current-color-scheme">.ColorScheme-Text{color:#e1e6ec}'
         '.ColorScheme-Background{color:#2c3746}.ColorScheme-Highlight{color:#1e9ab0}'
         '.ColorScheme-HighlightedText{color:#ffffff}.ColorScheme-NegativeText{color:#da4453}</style>')
STATES = [(True, 'normal'), (True, 'hover'), (True, 'pressed'),
          (False, 'normal'), (False, 'hover'), (False, 'pressed')]


def svg(width, height, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
            f'viewBox="0 0 {width} {height}">\n{STYLE}\n{body}\n</svg>\n')


def ink(cls, opacity=1.0):
    o = '' if opacity >= 1 else f' opacity="{opacity:g}"'
    return f'fill="currentColor" class="ColorScheme-{cls}"{o}'


def line(cls, opacity=1.0, width=1.8):
    o = '' if opacity >= 1 else f' opacity="{opacity:g}"'
    return (f'fill="none" stroke="currentColor" class="ColorScheme-{cls}" stroke-width="{width:g}" '
            f'stroke-linecap="round" stroke-linejoin="round"{o}')


def fade(x, y, w, h, cls, o0, o1, steps=16):
    """A horizontal opacity ramp in a colour-scheme colour. QtSvg does not resolve
    currentColor inside gradient stops, so the ramp is made of thin stepped rectangles."""
    out, step = [], w / steps
    for i in range(steps):
        o = o0 + (o1 - o0) * (i + .5) / steps
        if o > 0.004:
            out.append(f'<rect x="{x + i * step:.3f}" y="{y:g}" width="{step + .05:.3f}" height="{h:g}" {ink(cls, round(o, 3))}/>')
    return ''.join(out)


def white_line(width=1.8):
    return f'fill="none" stroke="#ffffff" stroke-width="{width:g}" stroke-linecap="round" stroke-linejoin="round"'


# Glyphs centred on (16, 16).
CHEVRON = {'close': 'M11 11L21 21M21 11L11 21', 'maximize': 'M11 18.5L16 13.5L21 18.5',
           'restore': 'M11 13.5L16 18.5L21 13.5', 'minimize': 'M11 20H21'}
BOX = {'close': 'M11.5 11.5L20.5 20.5M20.5 11.5L11.5 20.5', 'maximize': 'M11.5 11.5H20.5V20.5H11.5Z',
       'restore': 'M13.5 14.5H19.5V20.5H13.5ZM15.5 12.5H21.5V18.5',
       'minimize': 'M11.5 16H20.5'}
SMALL = {'close': 'M13 13L19 19M19 13L13 19', 'maximize': 'M13 17.5L16 14.5L19 17.5',
         'restore': 'M13 14.5L16 17.5L19 14.5', 'minimize': 'M13 16H19'}


def strip(draw, button):
    frames = []
    for k, (active, mode) in enumerate(STATES):
        frames.append(f'<g transform="translate({k * F} 0)">{draw(button, active, mode)}</g>')
    return svg(6 * F, F, '\n'.join(frames))


# ---------------------------------------------------------------- Luvarek (official)
def luvarek(button, active, mode):
    glyph = CHEVRON[button]
    if mode == 'normal':
        return f'<path d="{glyph}" {line("Text", 1 if active else .8)}/>'
    if button == 'close':
        dark = '<circle cx="16" cy="16" r="11.5" fill="#000000" opacity=".2"/>' if mode == 'pressed' else ''
        return (f'<circle cx="16" cy="16" r="11.5" {ink("NegativeText")}/>{dark}'
                f'<path d="{glyph}" {white_line()}/>')
    return (f'<circle cx="16" cy="16" r="11.5" {ink("Highlight", .5 if mode == "pressed" else .28)}/>'
            f'<path d="{glyph}" {line("Text")}/>')


# ---------------------------------------------------------------- Aquarelle: mosaic tiles
def aquarelle(button, active, mode):
    glyph = BOX[button] if button != 'maximize' else 'M12.5 12.5H19.5V19.5H12.5Z'
    if button == 'restore':
        glyph = 'M12.5 14.5H17.5V19.5H12.5ZM14.5 12.5H19.5V17.5'
    tile = 'x="7" y="7" width="18" height="18" rx="3.5"'
    if mode == 'normal':
        return (f'<rect {tile} {ink("Text", .16 if active else .09)}/>'
                f'<path d="{glyph}" {line("Text", .92 if active else .6, 1.6)}/>')
    fill = ink('NegativeText') if button == 'close' else ink('Highlight')
    dark = f'<rect {tile} fill="#000000" opacity=".22"/>' if mode == 'pressed' else ''
    glyph_ink = white_line(1.6) if button == 'close' else line('HighlightedText', 1, 1.6)
    return f'<rect {tile} {fill}/>{dark}<path d="{glyph}" {glyph_ink}/>'


def mosaic(x0, y0, size=4.2, gap=1.6):
    # A 6×4 tile pattern with gaps, as in the Aquarelle Dyno frame artwork (kr0s).
    rows = ['xx.xox', 'xxxo.x', '.xxox.', '.xx.o.']
    out = []
    for r, row in enumerate(rows):
        for c, ch in enumerate(row):
            if ch == '.':
                continue
            x, y = x0 + c * (size + gap), y0 + r * (size + gap)
            if ch == 'x':
                out.append(f'<rect x="{x:g}" y="{y:g}" width="{size:g}" height="{size:g}" rx="0.6" {ink("Text", .2)}/>')
            else:
                out.append(f'<rect x="{x + .5:g}" y="{y + .5:g}" width="{size - 1:g}" height="{size - 1:g}" rx="0.6" '
                           f'{line("Text", .3, 1)}/>')
    return '\n'.join(out)


def aquarelle_title(left):
    # 400 × 32: the ornament (a soft vertical band and the tile mosaic) sits in a cap
    # that keeps its aspect; the rest stretches and is transparent.
    if left:
        band, tiles, cap = 104, 98, [150, 0]
    else:
        band, tiles, cap = 356, 350, [0, 100]
    body = (fade(band - 22, 0, 24, 32, 'Text', 0, .13, 12) + fade(band + 2, 0, 20, 32, 'Text', .13, 0, 10)
            + '\n' + mosaic(tiles, 4))
    return svg(400, 32, body), cap


# ---------------------------------------------------------------- Marge: accent dots
def marge(button, active, mode):
    glyph = SMALL[button]
    if mode == 'normal':
        if not active:
            return f'<circle cx="16" cy="16" r="6" {ink("Text", .22)}/>'
        if button == 'close':
            return f'<circle cx="16" cy="16" r="6.5" {ink("Highlight")}/>'
        return f'<circle cx="16" cy="16" r="6" {ink("Text", .38)}/>'
    fill = ink('NegativeText') if button == 'close' else ink('Highlight')
    dark = '<circle cx="16" cy="16" r="9" fill="#000000" opacity=".22"/>' if mode == 'pressed' else ''
    glyph_ink = white_line(1.7) if button == 'close' else line('HighlightedText', 1, 1.7)
    return f'<circle cx="16" cy="16" r="9" {fill}/>{dark}<path d="{glyph}" {glyph_ink}/>'


def marge_title():
    # A thin accent line along the bottom, faded at both ends (100 × 32, caps of 30).
    body = (fade(0, 30, 30, 2, 'Highlight', 0, .85, 15) + f'<rect x="30" y="30" width="40" height="2" {ink("Highlight", .85)}/>'
            + fade(70, 30, 30, 2, 'Highlight', .85, 0, 15))
    return svg(100, 32, body), [30, 30]


# ---------------------------------------------------------------- Ned: engraved squares
def ned(button, active, mode):
    glyph = BOX[button]
    box = 'x="8.5" y="8.5" width="15" height="15" rx="1"'
    if mode == 'normal':
        return (f'<rect {box} {line("Text", .45 if active else .28, 1.2)}/>'
                f'<path d="{glyph}" {line("Text", 1 if active else .65, 1.6)}/>')
    fill = ink('NegativeText') if button == 'close' else ink('Highlight')
    glyph_ink = white_line(1.6) if button == 'close' else line('HighlightedText', 1, 1.6)
    inset = ('<path d="M9 23V9H23" fill="none" stroke="#000000" stroke-width="1.4" opacity=".35"/>'
             if mode == 'pressed' else
             '<path d="M9 23V9H23" fill="none" stroke="#ffffff" stroke-width="1" opacity=".25"/>')
    return f'<rect x="8" y="8" width="16" height="16" rx="1" {fill}/>{inset}<path d="{glyph}" {glyph_ink}/>'


def ned_title():
    # Engraved grip lines at the right end (before the buttons when they are on the right),
    # never behind the left-aligned title: the background is not mirrored with the buttons.
    lines = []
    for i in range(4):
        y = 11 + i * 3.4
        lines.append(f'<path d="M62 {y:g}H118" {line("Text", .16, 1.1)}/>')
        lines.append(f'<path d="M62 {y + 1.1:g}H118" fill="none" stroke="#000000" stroke-width="1" opacity=".18"/>')
    return svg(200, 32, '\n'.join(lines)), [0, 140]


# ---------------------------------------------------------------- Dark Teal: outlined keys
def teal(button, active, mode):
    glyph = BOX[button]
    key = 'x="7.5" y="7.5" width="17" height="17" rx="5"'
    if mode == 'normal':
        return (f'<rect {key} {line("Text", .3 if active else .18, 1.2)}/>'
                f'<path d="{glyph}" {line("Text", 1 if active else .62, 1.5)}/>')
    if button == 'close':
        dark = f'<rect {key} fill="#000000" opacity=".22"/>' if mode == 'pressed' else ''
        return f'<rect {key} {ink("NegativeText")}/>{dark}<path d="{glyph}" {white_line(1.5)}/>'
    return (f'<rect {key} {ink("Highlight", .5 if mode == "pressed" else .26)}/>'
            f'<rect {key} {line("Highlight", 1, 1.2)}/><path d="{glyph}" {line("Text", 1, 1.5)}/>')


def teal_title():
    # A hairline in the accent colour under the title, brightest at the centre.
    body = (fade(0, 31, 60, 1, 'Highlight', 0, .9, 20) + f'<rect x="60" y="31" width="80" height="1" {ink("Highlight", .9)}/>'
            + fade(140, 31, 60, 1, 'Highlight', .9, 0, 20))
    return svg(200, 32, body), [60, 60]


ESSORA = 'Essora Project'
KR0S = 'Tile mosaic and band after the Aquarelle Dyno 2.0 window decoration by kr0s (GPL-3.0).'
DECORATIONS = [
    # id, name, draw, buttons, layout, title options, title image, licence, credits, description, es
    ('luvarek', 'Luvarek', luvarek, dict(width=32, margin=2), ':T:NXC',
     dict(align='center', weight='medium', outline=True, separator=True), None, 'GPL-3.0-or-later', '',
     'The official Luvarek title bar: thin chevrons, accent-coloured highlight on hover.',
     'La barra de título oficial de Luvarek: chevrones finos y realce en el color de acento al pasar el puntero.'),
    ('aquarelle', 'Aquarelle', aquarelle, dict(width=26, margin=6), 'CNX:T:',
     dict(align='center', weight='bold', outline=True, separator=False), aquarelle_title(False), 'GPL-3.0-only', KR0S,
     'Mosaic tiles and a soft band, after the Aquarelle Dyno frame; buttons on the left.',
     'Mosaico de baldosas y una franja suave, como el marco Aquarelle Dyno; botones a la izquierda.'),
    ('aquarelle-left', 'Aquarelle Left', aquarelle, dict(width=26, margin=6), 'CNX:T:',
     dict(align='center', weight='bold', outline=True, separator=False), aquarelle_title(True), 'GPL-3.0-only', KR0S,
     'Aquarelle with the mosaic next to the buttons, as in the Aquarelle Dyno Left frame.',
     'Aquarelle con el mosaico junto a los botones, como en el marco Aquarelle Dyno Left.'),
    ('marge', 'Marge', marge, dict(width=26, margin=6), ':T:NXC',
     dict(align='left', weight='medium', outline=True, separator=False), marge_title(), 'GPL-3.0-or-later', '',
     'Accent dots that open into buttons, title on the left and a thin accent line.',
     'Puntos de acento que se abren en botones, título a la izquierda y una línea fina de acento.'),
    ('ned', 'Ned', ned, dict(width=28, margin=2), ':T:NXC',
     dict(align='left', weight='bold', outline=True, separator=True, mirror=False), ned_title(), 'GPL-3.0-or-later', '',
     'Square engraved buttons and grip lines, a sturdy classic look.',
     'Botones cuadrados grabados y líneas de agarre, un aspecto clásico y firme.'),
    ('dark-teal', 'Dark Teal', teal, dict(width=30, margin=4), ':T:NXC',
     dict(align='center', weight='medium', outline=True, separator=False), teal_title(), 'GPL-3.0-or-later', '',
     'Outlined keys and an accent hairline under the title.',
     'Teclas contorneadas y una línea fina de acento bajo el título.'),
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--output', type=Path, default=OUT)
    out = ap.parse_args().output
    version = (ROOT / 'VERSION').read_text().strip()
    gpl = (ROOT / 'LICENSE').read_text(encoding='utf-8')
    if out.exists():
        shutil.rmtree(out)
    for ident, name, draw, buttons, layout, title, title_image, licence, credit, description, es in DECORATIONS:
        d = out / ident
        d.mkdir(parents=True)
        files = {}
        for b in ('close', 'maximize', 'restore', 'minimize'):
            (d / f'{b}.svg').write_text(strip(draw, b), encoding='utf-8')
            files[b] = f'{b}.svg'
        t = dict(title)
        if title_image:
            image, cap = title_image
            (d / 'title.svg').write_text(image, encoding='utf-8')
            t.update(background='title.svg', slice=cap)
        meta = dict(format=1, id=ident, name=name, version=version, author=ESSORA, license=licence,
                    description=description, translations={'es': {'description': es}}, layout=layout, title=t,
                    buttons=dict(width=buttons['width'], margin=buttons['margin'], **files))
        (d / 'decoration.json').write_text(json.dumps(meta, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
        (d / 'LICENSE').write_text(gpl, encoding='utf-8')
        (d / 'CREDITS.md').write_text(
            f'# {name}\n\nLuvarek window decoration: {ESSORA}, 2026. {licence}; see LICENSE.\n'
            + (f'{credit}\n' if credit else '')
            + 'Generated by themes/tools/decorations.py; edit the generator, not the SVG files.\n',
            encoding='utf-8')
        print(ident) if out == OUT else None


if __name__ == '__main__':
    main()
