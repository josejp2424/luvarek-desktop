#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
from pathlib import Path
import json, re, subprocess, sys, tempfile, xml.etree.ElementTree as ET
root = Path(__file__).resolve().parents[1]
a = root/'themes/essora-artwork'
g = a/'global-themes/luvarek-essora'
d = a/'decorations/luvarek-essora'
t = json.loads((g/'theme.json').read_text())
j = json.loads((d/'decoration.json').read_text())
assert t['format']==2 and j['format']==1 and t['decoration']['style']==j['id']
assert t['panel']['style']=='essora' and t['panel']['height']==44
assert t['gtk_theme']=='Luvarek-Essora' and t['icons']=='Luvarek-Essora'
assert len(t['translations'])==len(j['translations'])==11
for key in ('close','maximize','minimize','restore'):
    svg=ET.parse(d/j['buttons'][key]).getroot()
    _,_,w,h=map(float,svg.attrib['viewBox'].split())
    assert abs(w/h-6)<.01
for name in (j['title']['background'],j['title']['inactive_background']): ET.parse(d/name)
icons=list((a/'icons/Luvarek-Essora').rglob('*.svg'))
assert len(icons)==126
for icon in icons: ET.parse(icon)
assert (a/'icons/Luvarek-Essora/index.theme').is_file()
wallpaper=(a/'backgrounds/luvarek-essora.jpg').read_bytes()
assert wallpaper[:2]==b'\xff\xd8' and wallpaper==(g/'wallpaper.jpg').read_bytes()
css=a/'gtk-themes/Luvarek-Essora/gtk-3.0/gtk.css'
assert css.read_bytes()==css.with_name('gtk-dark.css').read_bytes()
with tempfile.TemporaryDirectory() as tmp:
    out=Path(tmp)/'gtk.css'
    subprocess.run([sys.executable,str(a/'generate-gtk.py'),str(root/'third_party/adw-gtk3/gtk-dark.css'),str(out)],check=True)
    assert css.read_bytes()==out.read_bytes(), 'GTK3 theme differs from source generator'
assert re.search(r'@define-color accent_bg_color '+t['colors']['Highlight']+';', css.read_text(),re.I)
print('PASS: Essora theme, 126 SVG icons, decorations, wallpaper and reproducible GTK3 CSS')
