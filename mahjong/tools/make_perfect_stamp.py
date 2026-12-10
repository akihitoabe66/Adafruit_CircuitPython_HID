#!/usr/bin/env python3
"""麻雀クイズ「全問正解」の金のハンコ(img/perfect_stamp.webp)を作る。 使い方: python3 tools/make_perfect_stamp.py [フォント.ttf]
(ゲームの画面の字ではなく、絵として作る: 大きさを変えながら出しても、字の下ごしらえ(文字の絵の作りなおし)が起きないように)"""
import sys, os, math
from PIL import Image, ImageDraw, ImageFont, ImageFilter
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
FONT = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/fonts/opentype/ipafont-gothic/ipag.ttf'
S = 4; N = 256 * S   # 4倍で描いて、縮める(ふちを なめらかに)
im = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(im); c = N // 2
def disc(r, col): d.ellipse([c - r, c - r, c + r, c + r], fill=col)
disc(124 * S, (150, 96, 10, 255)); disc(121 * S, (255, 222, 96, 255)); disc(112 * S, (196, 132, 20, 255)); disc(109 * S, (255, 247, 220, 255))   # 金のふち2重 + 生成り色の地
d.ellipse([c - 100 * S, c - 100 * S, c + 100 * S, c + 100 * S], outline=(230, 170, 40, 255), width=2 * S)   # 内側の細い輪
for k in range(24):   # ふちの飾り(小さな点)
    a = k * math.pi / 12; x = c + math.cos(a) * 117 * S; y = c + math.sin(a) * 117 * S; r = 2.2 * S
    d.ellipse([x - r, y - r, x + r, y + r], fill=(150, 96, 10, 255))
RED = (206, 36, 28, 255)
def ctext(s, size, cy, col, stroke):
    f = ImageFont.truetype(FONT, size * S); w = d.textlength(s, font=f); d.text((c - w / 2, cy * S), s, font=f, fill=col, stroke_width=stroke * S, stroke_fill=col)
ctext('全問正解', 31, 38, RED, 0.6); ctext('満点', 100, 78, RED, 1.6)
d.line([c - 70 * S, 190 * S, c + 70 * S, 190 * S], fill=(230, 170, 40, 255), width=2 * S)
for k, x in enumerate((-48, 0, 48)):   # 星3つ
    cx, cy = c + x * S, 211 * S; pts = []
    for j in range(10):
        a = -math.pi / 2 + j * math.pi / 5; rr = (11 if j % 2 == 0 else 4.6) * S; pts.append((cx + math.cos(a) * rr, cy + math.sin(a) * rr))
    d.polygon(pts, fill=(226, 150, 20, 255))
im = im.resize((256, 256), Image.LANCZOS); out = os.path.join(R, 'img/perfect_stamp.webp'); im.save(out, 'WEBP', quality=92); print('ok', out, os.path.getsize(out), 'bytes')
