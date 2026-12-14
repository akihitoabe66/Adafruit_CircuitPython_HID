#!/usr/bin/env python3
"""小さく描く顔・認定証の、きれいに縮めた絵を作る。
  元の絵(顔176px・ずんだもん256px・認定証809px)から 一気に縮めて描くと、細かい模様が ちぎれて 画質が悪くなるため、
  あらかじめ 面積平均(LANCZOS)で縮めておく。 nui.js の fsm() が、描く大きさに合わせて 選ぶ。
  使い方: python3 tools/make_face_small.py      (img/uk の顔を直したら、もう一度 動かす)
  できるもの: img/fs/<32|48|72|96|128>/face/NN[_f].webp , img/fs/<..>/zunda/NN.webp , img/cert_s.webp , img/certface_s/NN.webp """
import glob, os
from PIL import Image, ImageFilter
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
LEVELS = (32, 48, 72, 96, 128)

def shrink(im, w, h):
    im = im.convert('RGB')
    out = im.resize((w, h), Image.LANCZOS)
    return out.filter(ImageFilter.UnsharpMask(radius=0.8, percent=140, threshold=2)) # 縮めて ぼやけた分を、ほんの少しだけ くっきり

def main():
    n = 0
    for sub, kind in (('chars/face', 'face'), ('zunda', 'zunda')):
        for f in sorted(glob.glob(os.path.join(ROOT, 'img/uk', sub, '*.webp'))):
            base = os.path.basename(f)
            im = Image.open(f)
            for lv in LEVELS:
                d = os.path.join(ROOT, 'img/fs', str(lv), kind); os.makedirs(d, exist_ok=True)
                shrink(im, lv, lv).save(os.path.join(d, base), 'WEBP', quality=92, method=6); n += 1
    cert = Image.open(os.path.join(ROOT, 'img/cert.webp')).convert('RGBA')
    w = 108; h = round(cert.height * w / cert.width)
    c = cert.resize((w, h), Image.LANCZOS).filter(ImageFilter.UnsharpMask(radius=0.6, percent=40, threshold=2))
    c.save(os.path.join(ROOT, 'img/cert_s.webp'), 'WEBP', quality=92, method=6); n += 1
    d = os.path.join(ROOT, 'img/certface_s'); os.makedirs(d, exist_ok=True)
    for f in sorted(glob.glob(os.path.join(ROOT, 'img/certface/*.webp'))):
        im = Image.open(f).convert('RGB'); s = Image.open(f).size
        im.resize((48, round(48 * s[1] / s[0])), Image.LANCZOS).save(os.path.join(d, os.path.basename(f)), 'WEBP', quality=92, method=6); n += 1
    print('作った絵:', n, '枚')

if __name__ == '__main__':
    main()
