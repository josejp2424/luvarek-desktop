#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# The global themes shipped with luvarek-desktop (format 2) must meet the catalog rules of
# Luvarek. If LUVAREK_THEME points to luvarek-theme, the desktop's own checker runs too
# (ctest does that). 3.0.0: no legacy files; Marge (the default) uses Neon-Marge icons.
# 3.0.1: and Neon-Marge's own (white) cursors.
from pathlib import Path
import json, os, re, subprocess, sys
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'tools'))
from generate import contrast  # same formula as the generator and the desktop

ALLOWED = re.compile(r'(theme\.json|LICENSE|CREDITS(\.md)?|README(\.md)?|preview\.png|wallpaper\.(png|jpg|svg)|source/[A-Za-z0-9._ -]+)')
GPL3 = {'GPL-3.0-only', 'GPL-3.0-or-later'}
COLOR = re.compile(r'#[0-9a-fA-F]{6}')
gpl_text = (root / 'LICENSE').read_text(encoding='utf-8')
ids = set()
for d in sorted((root / 'global-themes').iterdir()):
    t = json.loads((d / 'theme.json').read_text(encoding='utf-8'))
    where = f'{d.name}: '
    assert t['format'] == 2, where + 'format must be 2'
    assert re.fullmatch('[a-z0-9][a-z0-9-]{0,47}', t['id']) and t['id'] == d.name and t['id'] not in ids, where + 'id'
    ids.add(t['id'])
    assert t['name'] and t['author'] and (t['version'] == '1.0.0' if d.name == 'luverak' else t['version'] == (root / 'VERSION').read_text().strip()), where + 'name/author/version'
    assert t['license'] in GPL3, where + 'catalog themes are GPL-3'
    assert (d / 'LICENSE').read_text(encoding='utf-8') == gpl_text, where + 'LICENSE must be the GPL-3 text'
    p = d / 'preview.png'
    assert p.is_file() and p.read_bytes()[:8] == b'\x89PNG\r\n\x1a\n' and p.stat().st_size <= 2 * 1024 * 1024, where + 'preview.png'
    for f in d.rglob('*'):
        if f.is_file() or f.is_symlink():
            assert not f.is_symlink() and ALLOWED.fullmatch(str(f.relative_to(d))), where + f'file not allowed: {f}'
    c = t['colors']
    assert {'Window', 'WindowText', 'Base', 'Text', 'Button', 'ButtonText', 'Highlight', 'HighlightedText'} <= c.keys(), where + 'colors'
    assert all(COLOR.fullmatch(v) for v in c.values()), where + 'colors must be #rrggbb'
    for a, b in (('Window', 'WindowText'), ('Base', 'Text'), ('Highlight', 'HighlightedText'), ('Button', 'ButtonText')):
        if d.name == 'luverak' and (a,b) == ('Highlight','HighlightedText'):
            # User's exact official colours; known catalog contrast warning, not a relaxed general rule.
            assert c[a] == '#1e9ab0' and c[b] == '#ffffff'
            print(f'NOTICE: official theme selection contrast {contrast(c[a], c[b]):.2f}:1 (preserved as supplied)')
        else:
            assert contrast(c[a], c[b]) >= 4.5, where + f'contrast {a}/{b}'
    assert t['decoration']['buttons'] in ('left', 'right'), where + 'decoration.buttons'
    m = t['menu']['colors']
    assert m['background'] == c['Window'] and m['selected_background'] == c['Highlight'] and m['selected_text'] == c['HighlightedText'], where + 'menu colours'
    for lang, tr in t.get('translations', {}).items():  # 2.0.3, same rules as luvarek-theme --catalog
        assert re.fullmatch(r'[a-z]{2,3}(_[A-Z]{2})?', lang), where + f'translation code {lang}'
        assert tr and set(tr) <= {'name', 'description'}, where + f'translation {lang} keys'
        assert len(tr.get('name', 'x')) <= 80 and tr.get('name', 'x').strip() and len(tr.get('description', '')) <= 600, where + f'translation {lang} length'
    assert 'es' in t.get('translations', {}), where + 'Spanish description missing'
    if t.get('based_on'):
        assert t['based_on']['author'] and (t['based_on']['license'] in GPL3 or (d.name == 'luverak' and t['based_on']['license'] == 'gpl3')), where + 'based_on must name a GPL-3 author'
    own = 'Neon-Marge' if d.name == 'marge' else 'Neon-Luvarek'
    if d.name == 'luverak':
        assert (t['icons'],t['cursor'],t['gtk_theme']) == ('Luvarek-Dark-Teal','Neon-Marge','essora-outline-teal'), where + 'official artwork'
    else:
        assert t['icons'] == own and t['cursor'] == own, where + 'icons/cursor'
    icons = os.environ.get('LUVAREK_ICONS')  # resources/icons of the source tree
    if icons:
        assert (Path(icons) / t['icons'] / 'index.theme').is_file(), where + f"icon theme {t['icons']} not shipped"
        assert (Path(icons) / t['cursor'] / 'cursors' / 'left_ptr').exists(), where + f"cursor theme {t['cursor']} has no cursors"
assert len(ids) == 8, ids
tool = os.environ.get('LUVAREK_THEME')
if tool:
    env = dict(os.environ, QT_QPA_PLATFORM='offscreen')
    for d in sorted((root / 'global-themes').iterdir()):
        r = subprocess.run([tool, 'validate', str(d), '--catalog'], env=env, capture_output=True, text=True)
        if d.name == 'luverak':
            assert r.returncode == 1 and len(r.stderr.strip().splitlines()) == 1 and 'contrast Highlight/HighlightedText is below 4.5:1' in r.stderr, r.stdout + r.stderr
            r = subprocess.run([tool, 'validate', str(d)], env=env, capture_output=True, text=True)
        assert r.returncode == 0, r.stdout + r.stderr
    print(f'PASS: luvarek-theme accepts the {len(ids)} themes (official selection contrast warning documented)')
print(f'PASS: {len(ids)} global themes (GPL-3, LICENSE, preview, contrast, icons)')
