#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Luvarek's translations (dev36).

The code has the English text, in luvarek::ltr("…") (or ltr("…", "disambiguation")) and
LTR_NOOP("…"); translations/luvarek_<lang>.ts has one translation per text, in the single
context "Luvarek". The .ts files are ordinary Qt Linguist files: edit them with Qt Linguist,
Weblate or a text editor. lrelease compiles them at build time.

  python3 tools/i18n.py update        adds the new texts of the code to every .ts (unfinished,
                                      empty) and removes the ones the code no longer has
  python3 tools/i18n.py check         fails if a text has no translation in some language, a
                                      .ts has a text the code does not use, or a translation
                                      loses or adds a %1-style placeholder (ctest: i18n-check)
  python3 tools/i18n.py stats         what is missing, per language
  python3 tools/i18n.py add LANG      a new language: translations/luvarek_LANG.ts, all
                                      unfinished

Run them from anywhere; paths are relative to the source tree.
"""
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TS_DIR = ROOT / 'translations'
CONTEXT = 'Luvarek'
SOURCES = ('autostart', 'config', 'core', 'menu', 'notifications', 'panel', 'polkit', 'run',
           'screenshot', 'narrator/src', 'session', 'settingsd', 'widgets', 'wm', 'systemmonitor')
CALL = re.compile(r'(?<![\w])(?:luvarek::)?(ltr|LTR_NOOP)\s*\(')
PLACEHOLDER = re.compile(r'%(?:L?\d+|n)')


def literals(s, i):
    """Adjacent C++ string literals from s[i]: (text, end) or None."""
    parts = []
    j = i
    while True:
        k = j
        while k < len(s) and s[k] in ' \t\r\n':
            k += 1
        if s.startswith('u8"', k):
            k += 2
        if k >= len(s) or s[k] != '"':
            break
        m = k + 1
        out = bytearray()
        while s[m] != '"':
            if s[m] == '\\':
                c = s[m + 1]
                simple = {'n': '\n', 't': '\t', '"': '"', '\\': '\\', "'": "'"}
                if c in simple:
                    out += simple[c].encode()
                    m += 2
                elif c == 'u':
                    out += chr(int(s[m + 2:m + 6], 16)).encode()
                    m += 6
                elif c == 'x':
                    h = re.match(r'[0-9a-fA-F]+', s[m + 2:]).group(0)
                    out.append(int(h, 16))
                    m += 2 + len(h)
                else:
                    raise ValueError(f'unsupported escape \\{c}')
            else:
                out += s[m].encode()
                m += 1
        parts.append(out.decode('utf-8'))
        j = m + 1
    return (''.join(parts), j) if parts else None


def strip_comments(s):
    """The code without comments (same length and lines), string literals kept."""
    out = list(s)
    i, n = 0, len(s)
    while i < n:
        c = s[i]
        if c == '"' or (c == "'" and not (i and (s[i - 1].isalnum() or s[i - 1] == '_'))):
            q = c
            i += 1
            while i < n and s[i] != q:
                i += 2 if s[i] == '\\' else 1
            i += 1
        elif s.startswith('//', i):
            j = s.find('\n', i)
            j = n if j < 0 else j
            for k in range(i, j):
                out[k] = ' '
            i = j
        elif s.startswith('/*', i):
            j = s.find('*/', i + 2)
            j = n if j < 0 else j + 2
            for k in range(i, j):
                if out[k] != '\n':
                    out[k] = ' '
            i = j
        else:
            i += 1
    return ''.join(out)


def extract():
    """{(source, comment): [file:line, …]} for every translatable text in the code."""
    found, problems = {}, []
    for d in SOURCES:
        for p in sorted((ROOT / d).rglob('*')):
            if p.suffix not in ('.cpp', '.hpp', '.h') or not p.is_file():
                continue
            s = strip_comments(p.read_text(encoding='utf-8'))
            for m in CALL.finditer(s):
                line = s.count('\n', 0, m.start()) + 1
                where = f'{p.relative_to(ROOT)}:{line}'
                if s[max(0, m.start() - 8):m.start()].rstrip().endswith(('QString', 'define')):
                    continue  # the declaration / the macro itself
                a = literals(s, m.end())
                if not a:
                    if m.group(1) == 'ltr':
                        continue  # ltr(pointer): the text is marked with LTR_NOOP elsewhere
                    problems.append(f'{where}: LTR_NOOP needs a string literal')
                    continue
                text, k = a
                comment = ''
                while s[k] in ' \t\r\n':
                    k += 1
                if s[k] == ',' and m.group(1) == 'ltr':
                    b = literals(s, k + 1)
                    if not b:
                        problems.append(f'{where}: the disambiguation must be a string literal')
                        continue
                    comment = b[0]
                found.setdefault((text, comment), []).append(where)
    return found, problems


def read_ts(path):
    tree = ET.parse(path)
    root = tree.getroot()
    messages = {}
    for ctx in root.iter('context'):
        if ctx.findtext('name') != CONTEXT:
            continue
        for msg in ctx.iter('message'):
            src = msg.findtext('source') or ''
            com = msg.findtext('comment') or ''
            tr = msg.find('translation')
            text = (tr.text or '') if tr is not None else ''
            unfinished = tr is not None and tr.get('type') in ('unfinished', 'vanished', 'obsolete')
            messages[(src, com)] = (text, unfinished)
    return root.get('language'), messages


def esc(s):
    return (s.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')
            .replace('"', '&quot;').replace("'", '&apos;'))


def write_ts(path, language, messages):
    """Stable, sorted, without line numbers (so that moving code does not touch the .ts)."""
    out = ['<?xml version="1.0" encoding="utf-8"?>', '<!DOCTYPE TS>',
           f'<TS version="2.1" language="{language}">', '<context>', f'    <name>{CONTEXT}</name>']
    for (src, com) in sorted(messages, key=lambda k: (k[0].lower(), k[0], k[1])):
        text, unfinished = messages[(src, com)]
        out.append('    <message>')
        out.append(f'        <source>{esc(src)}</source>')
        if com:
            out.append(f'        <comment>{esc(com)}</comment>')
        attr = ' type="unfinished"' if unfinished or not text else ''
        out.append(f'        <translation{attr}>{esc(text)}</translation>')
        out.append('    </message>')
    out += ['</context>', '</TS>', '']
    path.write_text('\n'.join(out), encoding='utf-8')


def ts_files():
    return sorted(TS_DIR.glob('luvarek_*.ts'))


def update():
    found, problems = extract()
    for p in problems:
        print(p, file=sys.stderr)
    for path in ts_files():
        lang, old = read_ts(path)
        new = {k: old.get(k, ('', True)) for k in found}
        added = len([k for k in found if k not in old])
        removed = len([k for k in old if k not in found])
        write_ts(path, lang, new)
        print(f'{path.name}: {len(new)} texts, {added} new, {removed} removed')
    return 1 if problems else 0


def check():
    found, problems = extract()
    files = ts_files()
    if not files:
        problems.append('no translations/luvarek_*.ts')
    for path in files:
        lang, msgs = read_ts(path)
        for key in found:
            if key not in msgs:
                problems.append(f'{path.name}: missing {key[0]!r}' + (f' ({key[1]})' if key[1] else '')
                                + f' — run tools/i18n.py update ({found[key][0]})')
                continue
            text, unfinished = msgs[key]
            if unfinished or not text:
                problems.append(f'{path.name}: not translated {key[0]!r} ({found[key][0]})')
            elif sorted(PLACEHOLDER.findall(text)) != sorted(PLACEHOLDER.findall(key[0])):
                problems.append(f'{path.name}: placeholders differ in {key[0]!r}: {text!r}')
        for key in msgs:
            if key not in found:
                problems.append(f'{path.name}: {key[0]!r} is not used by the code — run tools/i18n.py update')
    for p in problems:
        print(p, file=sys.stderr)
    print(f'{len(found)} texts, {len(files)} languages, {len(problems)} problems')
    return 1 if problems else 0


def stats():
    found, _ = extract()
    for path in ts_files():
        lang, msgs = read_ts(path)
        done = sum(1 for k in found if k in msgs and msgs[k][0] and not msgs[k][1])
        print(f'{lang:6} {done}/{len(found)}')
    return 0


def add(lang):
    path = TS_DIR / f'luvarek_{lang}.ts'
    if path.exists():
        sys.exit(f'{path} exists')
    found, _ = extract()
    write_ts(path, lang, {k: ('', True) for k in found})
    print(f'{path}: {len(found)} texts to translate; add it to LUVAREK_LANGUAGES in CMakeLists.txt')
    return 0


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'update':
        sys.exit(update())
    if cmd == 'check':
        sys.exit(check())
    if cmd == 'stats':
        sys.exit(stats())
    if cmd == 'add' and len(sys.argv) == 3:
        sys.exit(add(sys.argv[2]))
    sys.exit(__doc__)
