#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# 0.1.4-41: every guide has 7 chapters and 6 real screenshots of its own language
# (resources/manual/images/<lang>/), the version comes from VERSION at build time
# (@LUVAREK_RELEASE@, never a hand-written number) and the key features are documented.
from pathlib import Path
from html.parser import HTMLParser
import re
root = Path(__file__).resolve().parents[1]
manual = root / 'resources/manual'
langs = {'en', 'ar', 'ca', 'de', 'es', 'fr', 'hu', 'it', 'ja', 'pt', 'ru', 'zh'}
shots = ['01-menu', '02-panel', '03-overview', '04-compositor', '05-compatibility', '06-shortcuts']
assert {p.stem for p in manual.glob('*.html')} == langs
class Guide(HTMLParser):
    def __init__(self, path, lang):
        super().__init__()
        self.path, self.lang_dir = path, lang
        self.chapters = 0; self.images = []
        self.lang = self.direction = None
    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == 'html': self.lang, self.direction = a.get('lang'), a.get('dir')
        if tag == 'h2': self.chapters += 1
        if tag == 'img':
            image = (self.path.parent / a['src']).resolve()
            assert image.is_file() and image.parent == manual / 'images' / self.lang_dir, image
            self.images.append(image.stem)
for lang in sorted(langs):
    path = manual / f'{lang}.html'
    g = Guide(path, lang); text = path.read_text(encoding='utf-8'); g.feed(text)
    assert g.lang == lang and g.direction == ('rtl' if lang == 'ar' else 'ltr')
    assert g.chapters == 7 and g.images == shots, (lang, g.images)
    assert text.count('@LUVAREK_RELEASE@') == 1 and not re.search(r'0\.1\.\d+-\d+', text), lang
    assert all(term in text for term in ('Panorama', 'Orbit', 'Elastic', 'Aura', 'Dust', 'Flow', 'Frost', 'Motion FX', 'XRender', 'OpenGL', 'Super+L', 'Super+V', 'luvarek-panel --overview')), lang
assert {p.name for p in (manual / 'images').iterdir()} == langs
print('12 localized guides, 7 chapters, 6 screenshots of their own language each: OK')
