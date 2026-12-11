#!/usr/bin/env python3
# 地図の下の「ずんだもんの顔」を 左右反転した絵(01_f.webp)を作る。 左に置くので、右(ひとこと)を向かせる。
# 使い方: python3 tools/make_zunda_flip.py   (img/zunda と img/uk/zunda の 01.webp → 01_f.webp)
import os
from PIL import Image, ImageOps
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
for d in ('img/zunda', 'img/uk/zunda'):
    im = Image.open(os.path.join(root, d, '01.webp')).convert('RGB')
    ImageOps.mirror(im).save(os.path.join(root, d, '01_f.webp'), quality=90)
    print(d + '/01_f.webp')
