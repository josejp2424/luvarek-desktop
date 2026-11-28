#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# dev32: a colour variant of the Neon-Luvarek icon theme, such as Neon-Marge.
#
# Neon-Luvarek's own colour is Luvarek green (#a1c124 and darker shades, in the folder
# icons and the symbolic places). A variant holds only the icons that use that colour,
# recoloured, plus the aliases that point to them, and inherits everything else from
# Neon-Luvarek. Recolouring keeps each shade's lightness relative to #a1c124 and takes the
# hue and saturation of the new colour, so the darker greens become darker shades of it.
#
#   python3 tools/neon-variant.py Neon-Marge "Neon Marge" "#1e9ab0"           # (re)generate
#   python3 tools/neon-variant.py Neon-Marge "Neon Marge" "#1e9ab0" --check   # what ctest runs
#
# dev33: --cursors "#rrggbb" also gives the variant its own cursors: Neon-Luvarek's black
# cursors made light, with that body colour (tools/xcursor-light.py). Neon-Marge uses
# --cursors "#EDF1F6".
#
# dev34: --symbolic "#rrggbb" gives the variant all of Neon-Luvarek's symbolic icons drawn in
# that colour, with the variant's colour instead (Neon-Luvarek's symbolic icons are #EDF1F6,
# Neon-Marge's #1e9ab0), and the aliases among them. Neon-Marge uses --symbolic "#EDF1F6".
import argparse, colorsys, filecmp, importlib.util, os, re, shutil, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ICONS = ROOT / 'resources' / 'icons'
SOURCE = ICONS / 'Neon-Luvarek'
BASE = '#a1c124'
SHADE = '#7a9900'  # the darker green of the symbolic places
HEX = re.compile(r'#[0-9a-fA-F]{6}\b')


def hls(c):
    return colorsys.rgb_to_hls(*(int(c[i:i + 2], 16) / 255 for i in (1, 3, 5)))


def greenish(c):
    h, l, s = hls(c)
    bh, bl, bs = hls(BASE)
    return s > 0.35 and abs(h - bh) < 0.06  # Luvarek's yellow-green, not greys or other hues


def recolour(c, target):
    h, l, s = hls(c)
    bh, bl, bs = hls(BASE)
    th, tl, ts = hls(target)
    nl = min(1.0, l * tl / bl)
    ns = min(1.0, s * ts / bs)
    r, g, b = colorsys.hls_to_rgb(th, nl, ns)
    return '#' + ''.join(f'{round(v * 255):02x}' for v in (r, g, b))


def coloured_files():
    files = []
    for p in sorted(SOURCE.rglob('*.svg')):
        if p.is_symlink() or 'cursors' in p.parts:
            continue
        text = p.read_text(encoding='utf-8', errors='replace').lower()
        # Only Luvarek's own recolouring (LUVAREK-NOTES.txt): upstream Neon has green icons
        # of its own (devices, file types) that are not Luvarek's colour.
        if BASE in text or SHADE in text:
            files.append(p.relative_to(SOURCE))
    return files


def aliases(targets):
    found = {}
    real = {(SOURCE / t).resolve() for t in targets}
    for p in sorted(SOURCE.rglob('*')):
        if p.is_symlink() and 'cursors' not in p.parts and p.resolve() in real:
            found[p.relative_to(SOURCE)] = os.readlink(p)
    return found


def symbolic_files(colour):
    """Neon-Luvarek's symbolic icons drawn in COLOUR (multicolour ones without it are inherited)."""
    files = []
    for p in sorted((SOURCE / 'symbolic').rglob('*.svg')):
        if not p.is_symlink() and colour in p.read_text(encoding='utf-8', errors='replace').lower():
            files.append(p.relative_to(SOURCE))
    return files


def symbolic_links():
    return {p.relative_to(SOURCE): os.readlink(p) for p in sorted((SOURCE / 'symbolic').rglob('*')) if p.is_symlink()}


def light_cursors(out, body):
    spec = importlib.util.spec_from_file_location('xcursor_light', Path(__file__).with_name('xcursor-light.py'))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.convert_dir(str(SOURCE / 'cursors'), str(out / 'cursors'), body, EDGE)


EDGE = '#232629'  # outline of the light cursors


def build(out, name, title, target, cursors=None, symbolic=None):
    files = coloured_files()
    links = aliases(files)
    ngreen = len(links)
    for f in files:
        text = (SOURCE / f).read_text(encoding='utf-8')
        text = HEX.sub(lambda m: recolour(m.group(0).lower(), target) if greenish(m.group(0).lower()) else m.group(0), text)
        (out / f).parent.mkdir(parents=True, exist_ok=True)
        (out / f).write_text(text, encoding='utf-8')
    sym = symbolic_files(symbolic) if symbolic else []
    for f in sym:
        if f in files:
            continue
        text = re.sub(re.escape(symbolic), target, (SOURCE / f).read_text(encoding='utf-8'), flags=re.I)
        (out / f).parent.mkdir(parents=True, exist_ok=True)
        (out / f).write_text(text, encoding='utf-8')
    if symbolic:
        for l, dest in symbolic_links().items():
            links.setdefault(l, dest)
    for l, dest in links.items():
        (out / l).parent.mkdir(parents=True, exist_ok=True)
        os.symlink(dest, out / l)
    # An alias whose icon the variant does not have (a multicolour icon, a colour app icon)
    # is left out: Neon-Luvarek's own alias is found through Inherits.
    for l in list(links):
        if not (out / l).exists():
            (out / l).unlink()
            del links[l]
    nsym = len([f for f in sym if f not in files])
    nsymlinks = len(links) - ngreen
    dirs = sorted({str(f.parent) for f in files} | {str(f.parent) for f in sym} | {str(l.parent) for l in links})
    # index.theme: the same sections as Neon-Luvarek for the directories used here.
    src = (SOURCE / 'index.theme').read_text(encoding='utf-8')
    inherits = re.search(r'^Inherits=(.*)$', src, re.M).group(1)
    sections = ''
    for d in dirs:
        m = re.search(r'^\[' + re.escape(d) + r'\]\n(?:[^\[\n].*\n?)*', src, re.M)
        if not m:
            sys.exit(f'{d}: no section in Neon-Luvarek/index.theme')
        sections += '\n' + m.group(0).rstrip('\n') + '\n'
    (out / 'index.theme').write_text(
        f'[Icon Theme]\nName={title}\nComment=Neon-Luvarek in {target} (Luvarek)\nExample=folder\n'
        f'Inherits=Neon-Luvarek,{inherits}\n\nDirectories={",".join(dirs)}\n{sections}', encoding='utf-8')
    for f in ('LICENSE', 'AUTHORS'):
        shutil.copy(SOURCE / f, out / f)
    ncur = light_cursors(out, cursors) if cursors else 0
    if cursors:
        cursor_note = (f'  - cursors: Neon-Luvarek\'s {ncur} cursors (Breeze, black) made light with\n'
                       f'    tools/xcursor-light.py: body {cursors}, outline {EDGE}; colour badges, the\n'
                       '    drop shadow and the white discs behind them unchanged. Same names and\n'
                       '    symbolic links as Neon-Luvarek.\n')
    else:
        cursor_note = ''
    symbolic_note = (f'  - symbolic: the {nsym} symbolic icons of Neon-Luvarek drawn in {symbolic}, with\n'
                     f'    {target} instead, and {nsymlinks} aliases among them, as in Neon-Luvarek. Multicolour\n'
                     '    symbolic icons and aliases to icons this theme does not have are inherited.\n'
                     if symbolic else '')
    tail = ("    Neon-Luvarek (Inherits=Neon-Luvarek,...).\n" if cursors else
            "    Neon-Luvarek (Inherits=Neon-Luvarek,...). The cursors are Neon-Luvarek's.\n")
    (out / 'LUVAREK-NOTES.txt').write_text(
        f'{name} — modification notice (GPL-3.0, section 5a)\n\n'
        'Origin\n'
        '  Neon-Luvarek (resources/icons/Neon-Luvarek), itself derived from Neon Icon\n'
        '  Theme by Akrata (Akr4ta), https://github.com/Akr4ta/neon-icon-theme, GPL-3.0\n'
        '  (LICENSE and AUTHORS in this directory, unchanged).\n\n'
        f'Modified by Essora Project, November 2026, with tools/neon-variant.py\n'
        f'  - The {len(files)} icons of Neon-Luvarek that use Luvarek green ({BASE} and its\n'
        f'    darker shades) recoloured to {target}: each shade keeps its lightness relative\n'
        f'    to {BASE} and takes the hue and saturation of {target}. Shapes unchanged.\n'
        f'  - {ngreen} aliases (symbolic links) that point to them, as in Neon-Luvarek.\n'
        + symbolic_note + cursor_note +
        '  - index.theme: only these directories; everything else is inherited from\n'
        + tail,
        encoding='utf-8')
    return len(files), ngreen


def same(a, b):
    """Two trees with the same files, contents and symbolic links."""
    def listing(r):
        return sorted(str(p.relative_to(r)) for p in r.rglob('*') if p.is_file() or p.is_symlink())
    if listing(a) != listing(b):
        return False
    for rel in listing(a):
        x, y = a / rel, b / rel
        if x.is_symlink() != y.is_symlink():
            return False
        if x.is_symlink():
            if os.readlink(x) != os.readlink(y):
                return False
        elif not filecmp.cmp(x, y, shallow=False):
            return False
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('name')
    ap.add_argument('title')
    ap.add_argument('colour')
    ap.add_argument('--cursors', metavar='#rrggbb', help='also make light cursors with this body colour')
    ap.add_argument('--symbolic', metavar='#rrggbb', help="also give it Neon-Luvarek's symbolic icons in this colour, recoloured")
    ap.add_argument('--check', action='store_true', help='fail if resources/icons/NAME is not what this script makes')
    a = ap.parse_args()
    if a.symbolic and not re.fullmatch(r'#[0-9a-fA-F]{6}', a.symbolic):
        sys.exit('--symbolic needs a colour like #EDF1F6')
    if a.cursors and not re.fullmatch(r'#[0-9a-fA-F]{6}', a.cursors):
        sys.exit('--cursors needs a colour like #EDF1F6')
    if not re.fullmatch(r'#[0-9a-fA-F]{6}', a.colour) or not re.fullmatch(r'Neon-[A-Za-z0-9-]+', a.name):
        sys.exit('usage: neon-variant.py Neon-Name "Title" "#rrggbb" [--check]')
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / a.name
        out.mkdir()
        n, l = build(out, a.name, a.title, a.colour.lower(), a.cursors.upper() if a.cursors else None,
                     a.symbolic.lower() if a.symbolic else None)
        dest = ICONS / a.name
        if a.check:
            if not dest.is_dir() or not same(out, dest):
                sys.exit(f'FAIL: {dest} differs from what tools/neon-variant.py makes; run it without --check')
            print(f'PASS: {a.name} matches ({n} recoloured icons, {l} aliases)')
            return
        if dest.exists():
            shutil.rmtree(dest)
        shutil.copytree(out, dest, symlinks=True)
        print(f'{a.name}: {n} recoloured icons, {l} aliases')


if __name__ == '__main__':
    main()
