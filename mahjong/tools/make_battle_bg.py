#!/usr/bin/env python3
"""対局のはじまり(顔の登場・サイコロ・「東一局」「勝負!」)の背景を作る。
元の絵: tools/battle_src/castle_sunset.webp(夕焼けの江戸の城下)
出力:   img/battle_bg.webp(1408x792。 名札・サイコロ・大きな文字が読めるよう、中央を暗くして 焼きこんである)
使い方: python3 tools/make_battle_bg.py
"""
import os
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H = 1408, 792
DARK, VIGN = 0.15, 0.35  # 全体を少し暗く / 中央をさらに暗く(外側は絵を生かす)


def main():
    src = Image.open(os.path.join(ROOT, 'tools', 'battle_src', 'castle_sunset.webp')).convert('RGB').resize((W, H), Image.LANCZOS)
    a = np.asarray(src).astype(np.float32)
    yy, xx = np.mgrid[0:H, 0:W]
    d = np.sqrt(((xx - W / 2) / (W / 2)) ** 2 + ((yy - H / 2) / (H / 2)) ** 2)
    c = np.clip(1 - d * 0.9, 0, 1)[..., None]
    out = a * (1 - DARK) * (1 - VIGN * c)
    Image.fromarray(out.clip(0, 255).astype(np.uint8)).save(os.path.join(ROOT, 'img', 'battle_bg.webp'), quality=70, method=6)


if __name__ == '__main__':
    main()
