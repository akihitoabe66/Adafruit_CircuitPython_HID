#!/usr/bin/env python3
"""対戦相手の名札の「強さ」の ☆(ふちだけの星: img/star_o.webp)と ★(塗った星: img/star_f.webp)の絵を作る。 ふたつは 外がわの形が ぴったり 同じ。
 星の ふちを 文字や 横線で 描くと、 とがった先で 線が細く切れて かすれて 見える ので、 なめらかな 絵にした(16倍で描いて 縮める)。 24x24・金色(240,190,40)・中は すきとおる。"""
import math, os
from PIL import Image, ImageDraw
IMG = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'img')
S, N = 16, 24                       # 16倍で描く / 仕上がり 24x24
def make(fill_in, name):
    im = Image.new('RGBA', (N * S, N * S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    cx, cy, R, W = N * S / 2, N * S / 2 + 0.6 * S, 9.3 * S, 1.8 * S   # 星の中心
    P = []
    for i in range(10):
        a = -math.pi / 2 + i * math.pi / 5; r = R if i % 2 == 0 else R * 0.4
        P.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    gold = (240, 190, 40, 255)
    if fill_in: d.polygon(P, fill=gold)
    d.line(P + [P[0], P[1]], fill=gold, width=int(W), joint='curve')
    for p in P: d.ellipse([p[0] - W / 2, p[1] - W / 2, p[0] + W / 2, p[1] + W / 2], fill=gold)
    im.resize((N, N), Image.LANCZOS).save(os.path.join(IMG, name), 'WEBP', lossless=True)
make(False, 'star_o.webp'); make(True, 'star_f.webp')
print('ok')
