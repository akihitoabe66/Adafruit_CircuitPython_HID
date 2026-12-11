#!/usr/bin/env python3
# 認定証の顔写真: 段位ごとに ちがうずんだもんの顔(img/certface/NN.webp。 NN = 段位の番号: 01=初段 … 10=名人 / 11=永世名人)。
# 背景は 切りぬかず、浮世絵ふうの もとの絵(img/uk/zunda)を そのまま、証明写真の わく(縦長 54:65)に合わせて 左右だけ 切る。
# 11(永世名人)は、手で作った 「中を持ってウインク」の絵(img/certface/11.webp)を そのまま使う(このスクリプトでは 作らない)。
# 使い方: python3 tools/make_certface.py
import os
from PIL import Image
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); OUT = os.path.join(ROOT, 'img', 'certface'); SRC = os.path.join(ROOT, 'img', 'uk', 'zunda'); os.makedirs(OUT, exist_ok=True)
# 段位の番号 → もとの絵の番号(img/uk/zunda/NN.webp)。 文字が入る絵(びっくり・フーッ・勝ち・負け・ドキドキ)は 使わない
FACES = {1: 12, 2: 3, 3: 9, 4: 1, 5: 2, 6: 4, 7: 16, 8: 8, 9: 11, 10: 7}  # 初段 えっ? / 二段 かんがえる / 三段 しゅうちゅう / 四段 にこにこ / 五段 うれしい / 六段 がんばる / 七段 ゆびさし / 八段 大わらい / 九段 うでぐみ / 名人 ドヤ顔
for d, n in FACES.items():
    im = Image.open(os.path.join(SRC, '%02d.webp' % n)).convert('RGB'); w, h = im.size; cw = int(round(h * 54 / 65)); x0 = (w - cw) // 2
    im.crop((x0, 0, x0 + cw, h)).save(os.path.join(OUT, '%02d.webp' % d), 'WEBP', quality=94, method=6)
print('ok')
