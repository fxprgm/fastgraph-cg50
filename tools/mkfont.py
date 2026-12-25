"""Draw the two sizes of the app's font into C tables of 4-bit coverage (printable ASCII).

usage: python3 tools/mkfont.py "tools/fonts/JetBrainsMono[wght].ttf" src/font.inc [preview.png]
Every glyph is in a cell as wide as the advance; a row of it is one 32-bit word, 4 bits a pixel
from the left. Needs Pillow.
"""
import sys
from PIL import Image, ImageDraw, ImageFont

# name, size in pixels (which gives the advance), weight, advance, rows above the baseline, rows below
FONTS = [
    ('text', 13.33, 600, 8, 13, 3),
    ('small', 11.66, 600, 7, 11, 3),
]


# The bars of these fall between the rows of pixels; the pale rows above and below would make = look
# like three bars
BARS = '=+-'


def bar(a):
    return 0 if a < 45 else a if a > 200 else a // 2


def glyph(font, ch, w, up, down):
    im = Image.new('L', (w + 4, up + down + 4), 0)
    ImageDraw.Draw(im).text((2, up + 2), ch, font=font, fill=255, anchor='ls')
    return im


def main(ttf, out, preview=None):
    c = ['/* Made by tools/mkfont.py from JetBrains Mono (SIL Open Font License 1.1, see',
         '   tools/fonts/OFL-JetBrainsMono.txt) */']
    sheets = []
    for name, size, weight, w, up, down in FONTS:
        font = ImageFont.truetype(ttf, size)
        font.set_variation_by_axes([weight])
        rows = up + down
        sheet = Image.new('L', (16 * w, 6 * rows), 255)
        c.append(f'#define {name.upper()}_UP {up}')
        c.append(f'static const uint32_t {name}_glyphs[95][{rows}] = {{')
        for i in range(95):
            im = glyph(font, chr(32 + i), w, up, down)
            if chr(32 + i) in BARS:
                im = im.point(bar)
            px = im.load()
            lost = sum(px[x, y] for y in range(im.height) for x in range(im.width)
                       if not (2 <= x < w + 2 and 2 <= y < rows + 2))
            if lost > 255:
                print(f'{name}: {chr(32 + i)!r} sticks out of its cell ({lost / 255:.1f} pixels)')
            words = []
            for y in range(rows):
                v = 0
                for x in range(w):
                    a = (px[x + 2, y + 2] * 15 + 127) // 255
                    v = v << 4 | a
                    sheet.putpixel((i % 16 * w + x, i // 16 * rows + y), 255 - a * 17)
                words.append(v << 4 * (8 - w))
            c.append('\t{' + ', '.join(f'0x{v:08x}' for v in words) + '},')
        c.append('};')
        sheets.append(sheet)
    open(out, 'w').write('\n'.join(c) + '\n')
    if preview:
        im = Image.new('L', (max(s.width for s in sheets), sum(s.height for s in sheets)), 255)
        y = 0
        for s in sheets:
            im.paste(s, (0, y))
            y += s.height
        im.save(preview)


main(*sys.argv[1:])
