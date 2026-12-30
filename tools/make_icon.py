#!/usr/bin/env python3
"""يولد أيقونة اللغة بكلمة «عرب» مرسومة مسارات (لا تعتمد على خطوط الجهاز).
الاستعمال: make_icon.py <خط.ttf>   — يتطلب uharfbuzz و fonttools و cairosvg. الخط المستعمل: Noto Kufi Arabic (رخصة OFL)."""
import pathlib, sys
import uharfbuzz as hb, cairosvg
from fontTools.ttLib import TTFont
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.transformPen import TransformPen

def word(font_path, text):
    face = hb.Face(hb.Blob.from_file_path(font_path)); font = hb.Font(face)
    buf = hb.Buffer(); buf.add_str(text); buf.guess_segment_properties(); hb.shape(font, buf)
    tt = TTFont(font_path); glyphs = tt.getGlyphSet(); order = tt.getGlyphOrder()
    pen, bounds = SVGPathPen(glyphs), BoundsPen(glyphs); x = 0
    for info, pos in zip(buf.glyph_infos, buf.glyph_positions):
        for target in (pen, bounds):
            glyphs[order[info.codepoint]].draw(TransformPen(target, (1, 0, 0, 1, x + pos.x_offset, pos.y_offset)))
        x += pos.x_advance
    return pen.getCommands(), bounds.bounds

def svg(path, box, size=256, margin=0.11, radius=0.2):
    x0, y0, x1, y1 = box
    scale = min(size * (1 - 2 * margin) / (x1 - x0), size * (1 - 2 * margin) / (y1 - y0))
    tx = size / 2 - scale * (x0 + x1) / 2; ty = size / 2 + scale * (y0 + y1) / 2
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {size} {size}">'
            f'<rect width="{size}" height="{size}" rx="{size * radius:g}" fill="#0e6e5c"/>'
            f'<path transform="translate({tx:.2f} {ty:.2f}) scale({scale:.5f} {-scale:.5f})" fill="#ffffff" d="{path}"/></svg>\n')

root = pathlib.Path(__file__).resolve().parents[1] / 'vscode-extension' / 'icons'
path, box = word(sys.argv[1], 'عرب')
(root / 'arab.svg').write_text(svg(path, box), encoding='utf-8')
cairosvg.svg2png(bytestring=svg(path, box).encode(), write_to=str(root / 'arab.png'), output_width=256, output_height=256)
# أيقونة الملف تُعرض بعرض 16 بكسل: هامش أصغر لتبقى الكلمة مقروءة
small = svg(path, box, margin=0.04, radius=0.12)
(root / 'arab-file.svg').write_text(small, encoding='utf-8')
cairosvg.svg2png(bytestring=small.encode(), write_to=str(root / 'arab-file.png'), output_width=64, output_height=64)
print('تم')
