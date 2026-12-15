#!/usr/bin/env python3
"""昇段の認定証の画面の 紙吹雪(img/confetti_0〜5.webp): 色ちがいの 小さな 細長い紙。"""
import os
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__))
COLS = [(255, 214, 50), (240, 70, 70), (80, 170, 255), (110, 220, 120), (255, 140, 200), (255, 255, 255)]
for i, c in enumerate(COLS):
    S = 4; w, h = 14, 8
    im = Image.new('RGBA', (w * S, h * S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, w * S - 1, h * S - 1), radius=S, fill=c + (255,))
    d.rectangle((S, S, w * S - S - 1, S * 3), fill=tuple(min(255, v + 45) for v in c) + (255,))
    im.resize((w, h), Image.LANCZOS).save(os.path.join(HERE, '..', 'img', 'confetti_%d.webp' % i), 'WEBP', quality=90)
print('ok')
