#!/usr/bin/env python3
"""Writes fonts.js: each version's typefaces as the small bitmaps the FM-1 would hold (4 bits a pixel, the pixel face 1).
make_fonts.py <folder of the .ttf files from github.com/google/fonts>"""
import base64, io, json, os, sys
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from PIL import Image, ImageDraw, ImageFont
src, here = sys.argv[1], os.path.dirname(os.path.abspath(__file__))
ALL = ''.join(map(chr, range(32, 127))); BIG = 'ABCDEFG'; QUAL = 'majdinsu0123456789/+M '
#        name      file                              px  axes               letters   bits
FACES = [('sky.s', 'BarlowSemiCondensed-SemiBold', 14, {}, ALL, 4), ('sky.m', 'BigShoulders', 23, {'wght': 800}, ALL, 4),
         ('sky.l', 'BigShoulders', 36, {'wght': 800}, QUAL, 4), ('sky.x', 'BigShoulders', 92, {'wght': 900}, BIG, 4),
         ('choir.s', 'Grandstander', 13, {'wght': 750}, ALL, 4), ('choir.m', 'Grandstander', 20, {'wght': 850}, ALL, 4),
         ('choir.l', 'Grandstander', 30, {'wght': 850}, QUAL, 4), ('choir.x', 'Grandstander', 64, {'wght': 900}, BIG, 4),
         ('run.s', 'Jersey10-Regular', 0, {}, ALL, 1), ('run.t', 'Jersey15-Regular', 0, {}, ALL, 1),
         ('line.s', 'Overpass', 13, {'wght': 750}, ALL, 4), ('line.m', 'Overpass', 19, {'wght': 800}, ALL, 4),
         ('line.l', 'Overpass', 30, {'wght': 800}, QUAL + BIG, 4), ('line.x', 'Overpass', 60, {'wght': 900}, BIG, 4),
         ('bloom.s', 'AlegreyaSans-Bold', 15, {}, ALL, 4), ('bloom.m', 'YesevaOne-Regular', 19, {}, ALL, 4),
         ('bloom.l', 'YesevaOne-Regular', 28, {}, QUAL, 4), ('bloom.x', 'YesevaOne-Regular', 66, {}, BIG, 4)]
def sign(px, sharp, bits):                                   # the typefaces have no sharp or flat
    h = max(7, int(px * .62)); w = max(5, int(px * (.38 if sharp else .32))); S = 8; t = max(8, int(px * .085 * S))
    im = Image.new('L', (w * S, h * S), 0); d = ImageDraw.Draw(im); W, H = w * S, h * S
    if sharp:
        for x in (.32, .68): d.rectangle([x * W - t / 2, (.07 if x > .5 else .13) * H, x * W + t / 2, (.87 if x > .5 else .93) * H], fill=255)
        for y in (.36, .64): d.polygon([(0, (y + .06) * H - t * .7), (W, (y - .06) * H - t * .7), (W, (y - .06) * H + t * .7), (0, (y + .06) * H + t * .7)], fill=255)
    else:
        d.ellipse([-W * .5, H * .45, W * .95, H * 1.0], fill=255); d.ellipse([-W * .35, H * .45 + t, W * .95 - t * 1.1, H - t], fill=0); d.rectangle([0, 0, t, H], fill=255)
    return im.resize((w, h), Image.LANCZOS)
out = {}
for name, file, px, axes, chars, bits in FACES:
    f = TTFont(os.path.join(src, file + '.ttf'))
    if 'fvar' in f:
        loc = {a.axisTag: a.defaultValue for a in f['fvar'].axes}; loc.update(axes)
        if 'opsz' in loc: loc['opsz'] = max(10, min(72, px))
        f = instantiateVariableFont(f, loc)
    b = io.BytesIO(); f.save(b); b.seek(0)
    if not px:                                               # a pixel face: the size where one of its pixels is one of ours
        gs, cs = f['glyf'], set()
        for g in ('H', 'E', 'n'): cs |= {c for xy in gs[g].coordinates for c in xy}
        from math import gcd; from functools import reduce
        px = round(f['head'].unitsPerEm / reduce(gcd, [c for c in cs if c]))
    font = ImageFont.truetype(b, px); cap = -font.getbbox('H', anchor='ls')[1]; g, data = {}, bytearray()
    def add(code, im, x, y, adv):
        w, h = im.size; g[code] = [len(data), w, h, adv, x, y]; data.extend((v + 8) // 17 if bits == 4 else 15 * (v > 127) for v in im.getdata())
    for ch in dict.fromkeys(chars):
        x0, y0, x1, y1 = font.getbbox(ch, anchor='ls'); adv = round(font.getlength(ch) + (.35 if px < 16 and bits == 4 else 0))
        if x1 <= x0: g[ch] = [0, 0, 0, adv, 0, 0]; continue
        im = Image.new('L', (x1 - x0, y1 - y0), 0); d = ImageDraw.Draw(im)
        d.text((-x0, -y0), ch, font=font, fill=255, anchor='ls'); add(ch, im, x0, cap + y0, adv)
    if bits == 4:
        for ch, sharp in (('\u266f', 1), ('\u266d', 0)):
            im = sign(px * (.72 if px > 50 else 1.05), sharp, bits); add(ch, im, 1, 0 if px > 50 else cap - im.size[1], im.size[0] + 2)
    size = len(data) * bits // 8 + len(g) * 8 + 128
    n = bytes((data[i] | (data[i + 1] if i + 1 < len(data) else 0) << 4) for i in range(0, len(data), 2))
    out[name] = {'px': px, 'cap': cap, 'size': size, 'g': g, 'd': base64.b64encode(n).decode()}; print(name, px, 'px, cap', cap, size, 'bytes')
open(os.path.join(here, 'fonts.js'), 'w').write('// Made by make_fonts.py. Do not edit.\nexport default ' + json.dumps(out, ensure_ascii=False, separators=(',', ':')).replace('"d":', '\n"d":') + ';\n')
