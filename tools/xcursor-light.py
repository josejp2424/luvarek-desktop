#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# dev33: light version of a dark (Breeze-style) Xcursor theme, used by tools/neon-variant.py
# for the white cursors of Neon-Marge (from Neon-Luvarek's black ones).
"""
Turn a dark (Breeze-style) Xcursor theme into a light one.

Opaque neutral pixels are inverted: the black body becomes BODY and the white
outline becomes EDGE. Semi-transparent neutral pixels (outline anti-aliasing
over the drop shadow) are darkened the same way; the black shadow stays.
Coloured pixels (badges, dots) are kept, and so are neutral glyphs fully
enclosed by colour (the "?" on the blue badge, the "W", the "+"), plus a
one-pixel ring around them so their anti-aliasing is untouched.
White that is not near the black body (the disc behind the busy arcs, the
white ring around a badge) is not outline, so it also stays white: only white
within a few pixels of the body (1/16 of the image width, at least 2) is inverted, except white areas closed in
by the body (the lens of the zoom cursors), which are inverted whole, and
cursors with no colour at all, which are inverted whole as well.

Standalone: python3 tools/xcursor-light.py SRC_DIR DEST_DIR [#body] [#edge]
"""
import os, sys
import struct

# Xcursor files: header, table of contents, then image (and comment) chunks.
IMG=0xfffd0002; CMT=0xfffe0001
def read(path):
    d=open(path,'rb').read()
    assert d[:4]==b'Xcur', path
    hsize,ver,ntoc=struct.unpack_from('<III',d,4)
    chunks=[]
    for i in range(ntoc):
        t,sub,pos=struct.unpack_from('<III',d,hsize+i*12)
        if t==IMG:
            _,_,_,cver,w,h,xh,yh,delay=struct.unpack_from('<9I',d,pos)
            px=list(struct.unpack_from('<%dI'%(w*h),d,pos+36))
            chunks.append(dict(type=t,sub=sub,ver=cver,w=w,h=h,xh=xh,yh=yh,delay=delay,px=px))
        else:
            csize,_,_,cver=struct.unpack_from('<4I',d,pos)
            chunks.append(dict(type=t,sub=sub,raw=d[pos:pos+csize+ (struct.unpack_from('<I',d,pos+16)[0] if t==CMT else 0)]))
    return ver,chunks
def write(path,ver,chunks):
    ntoc=len(chunks); hsize=16
    body=b''; toc=b''; pos=hsize+12*ntoc
    for c in chunks:
        if c['type']==IMG:
            blob=struct.pack('<9I',36,IMG,c['sub'],c['ver'],c['w'],c['h'],c['xh'],c['yh'],c['delay'])+struct.pack('<%dI'%len(c['px']),*c['px'])
        else:
            blob=c['raw']
        toc+=struct.pack('<III',c['type'],c['sub'],pos)
        body+=blob; pos+=len(blob)
    open(path,'wb').write(b'Xcur'+struct.pack('<III',hsize,ver,ntoc)+toc+body)


NEUTRAL = 40   # max chroma (max-min) of a neutral pixel
SOLID = 250    # alpha from which a pixel counts as body/outline, not shadow

def hexrgb(s):
    s = s.lstrip('#'); return tuple(int(s[i:i+2], 16) for i in (0, 2, 4))

def unpm(p):
    a = p >> 24; r, g, b = (p >> 16) & 255, (p >> 8) & 255, p & 255
    if a == 0: return 0, 0, 0, 0
    return min(255, r*255//a), min(255, g*255//a), min(255, b*255//a), a

def convert(img, body, edge):
    w, h, px = img['w'], img['h'], img['px']
    rgba = [unpm(p) for p in px]
    def chroma(c): return max(c[:3]) - min(c[:3])
    # 0 transparent/semi, 1 dark neutral, 2 light neutral, 3 colour (opaque)
    cls = []
    for c in rgba:
        if c[3] < SOLID: cls.append(0)
        elif chroma(c) >= NEUTRAL: cls.append(3)
        else: cls.append(2 if sum(c[:3]) >= 384 else 1)
    keep = [False]*(w*h)
    whole = [False]*(w*h)   # light areas closed in by the body: invert whole
    seen = [False]*(w*h)
    for start in range(w*h):
        if seen[start] or cls[start] not in (1, 2): continue
        kind = cls[start]; comp = []; stack = [start]; seen[start] = True
        enclosed = True; bybody = True
        while stack:
            i = stack.pop(); comp.append(i); x, y = i % w, i // w
            for dx, dy in ((1,0),(-1,0),(0,1),(0,-1)):
                nx, ny = x+dx, y+dy
                if not (0 <= nx < w and 0 <= ny < h):
                    enclosed = bybody = False; continue
                j = ny*w+nx
                if cls[j] == kind:
                    if not seen[j]: seen[j] = True; stack.append(j)
                else:
                    if cls[j] != 3: enclosed = False
                    if cls[j] == 0: bybody = False
        if kind == 2 and bybody and not enclosed:
            for i in comp: whole[i] = True
        if enclosed:
            for i in comp:
                x, y = i % w, i // w
                for dx in (-1, 0, 1):
                    for dy in (-1, 0, 1):
                        nx, ny = x+dx, y+dy
                        if 0 <= nx < w and 0 <= ny < h: keep[ny*w+nx] = True
    # Chebyshev distance to the dark body, for telling outline from white fill
    reach = max(2, w // 16)
    INF = 1 << 30
    dist = [INF]*(w*h); queue = []
    for i in range(w*h):
        if cls[i] == 1 and not keep[i]: dist[i] = 0; queue.append(i)
    head = 0
    while head < len(queue):
        i = queue[head]; head += 1
        if dist[i] >= reach + 1: continue
        x, y = i % w, i // w
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                nx, ny = x+dx, y+dy
                if 0 <= nx < w and 0 <= ny < h and dist[ny*w+nx] == INF:
                    dist[ny*w+nx] = dist[i] + 1; queue.append(ny*w+nx)
    if 3 not in cls:   # no colour at all (crosshair, arrows): plain inversion
        whole = [True]*(w*h)
    out = []
    for i, p in enumerate(px):
        a = p >> 24
        if a == 0 or keep[i]: out.append(p); continue
        if not whole[i] and dist[i] > (reach if cls[i] == 2 else reach + 1):
            out.append(p); continue
        r, g, b, _ = rgba[i]
        cw = max(0.0, min(1.0, 1 - (max(r,g,b) - min(r,g,b) - 16) / 48))  # neutral weight
        if cw == 0: out.append(p); continue
        t = (r + g + b) / 765.0                       # share of white (outline)
        if a >= SOLID:
            n = [t*e + (1-t)*bd for e, bd in zip(edge, body)]
        else:
            # premultiplied: white part -> edge, black part stays shadow
            n = [t*e for e in edge]
        nc = [cw*v + (1-cw)*o for v, o in zip(n, (r, g, b))]
        pr, pg, pb = (min(a, int(round(v * a / 255))) for v in nc)
        out.append((a << 24) | (pr << 16) | (pg << 8) | pb)
    img['px'] = out


def convert_file(src, dst, body, edge):
    ver, chunks = read(src)
    for c in chunks:
        if c['type'] == IMG:
            convert(c, body, edge)
    write(dst, ver, chunks)


def convert_dir(src, dst, body='#EDF1F6', edge='#232629'):
    """Converts every cursor of SRC into DST; symbolic links are copied as links."""
    body, edge = hexrgb(body), hexrgb(edge)
    os.makedirs(dst, exist_ok=True)
    n = 0
    for f in sorted(os.listdir(src)):
        s, d = os.path.join(src, f), os.path.join(dst, f)
        if os.path.lexists(d):
            os.remove(d)
        if os.path.islink(s):
            os.symlink(os.readlink(s), d)
            continue
        convert_file(s, d, body, edge)
        n += 1
    return n


if __name__ == '__main__':
    if len(sys.argv) < 3:
        sys.exit('usage: xcursor-light.py SRC_DIR DEST_DIR [#body] [#edge]')
    n = convert_dir(*sys.argv[1:5])
    print(f'{n} cursors converted into {sys.argv[2]}')
