#!/usr/bin/env python3
"""Генерирует firmware/src/common/lf_fonts.h из Fira Sans (SIL OFL 1.1).
Запуск: python3 tools/make_fonts.py <папка с FiraSans-*.ttf>  (нужен Pillow)."""
import sys, os
from PIL import Image, ImageDraw, ImageFont

src = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/fonts/truetype/google-fonts/ofl/firasans'
chars = sorted(set(list(range(0x20,0x7F)) + [0xB7,0x2013,0x2014,0x2192] + list(range(0x400,0x460)) + [0x490,0x491]))
out = ['#pragma once','// Сгенерировано tools/make_fonts.py. Шрифт Fira Sans, лицензия SIL Open Font License 1.1.',
       '#include <Arduino.h>','','namespace LfFonts {','',
       'struct Glyph { uint16_t code; uint16_t offset; uint8_t w, h, adv; int8_t dx, dy; };',
       'struct Font { const uint8_t* bits; const Glyph* glyphs; uint16_t count; uint8_t cap; };','']
for name, style, size in [('Hero','ExtraBold',54),('Big','ExtraBold',34),('Med','SemiBold',20),('Small','Medium',17)]:
    f = ImageFont.truetype(os.path.join(src, f'FiraSans-{style}.ttf'), size)
    bits, gl = bytearray(), []
    cap = -f.getbbox('Н', mode='1', anchor='ls')[1]
    for c in chars:
        ch = chr(c)
        x0,y0,x1,y1 = f.getbbox(ch, mode='1', anchor='ls')
        w,h = max(0,x1-x0), max(0,y1-y0)
        off = len(bits)
        if w and h:
            im = Image.new('1',(w,h),0)
            d = ImageDraw.Draw(im); d.fontmode='1'
            d.text((-x0,-y0), ch, font=f, fill=1, anchor='ls')
            acc=n=0
            for y in range(h):
                for x in range(w):
                    acc = (acc<<1) | (1 if im.getpixel((x,y)) else 0); n+=1
                    if n==8: bits.append(acc); acc=n=0
            if n: bits.append(acc<<(8-n))
        gl.append(f'{{0x{c:04X},{off},{w},{h},{round(f.getlength(ch))},{x0},{y0}}}')
    assert len(bits) < 65536
    out.append(f'const uint8_t k{name}Bits[] PROGMEM = {{')
    out += [''.join(f'0x{b:02X},' for b in bits[i:i+20]) for i in range(0,len(bits),20)]
    out.append('};')
    out.append(f'const Glyph k{name}Glyphs[] PROGMEM = {{')
    out += [','.join(gl[i:i+4])+',' for i in range(0,len(gl),4)]
    out.append('};')
    out.append(f'const Font {name} = {{k{name}Bits, k{name}Glyphs, {len(gl)}, {cap}}};')
    out.append('')
    print(name, len(bits), 'bytes')
out.append('} // namespace LfFonts')
p = os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','firmware','src','common','lf_fonts.h')
open(p,'w',encoding='utf-8').write('\n'.join(out)+'\n')
