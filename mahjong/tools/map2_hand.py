#!/usr/bin/env python3
# 手で引いてもらった線(tools/map2_hand.json)を、地図の道すじ native/app/map2data.js の おすすめ(伊勢あり)に 反映する。
# 何回 実行しても 同じ結果(上書き)。 tools/make_map2_assets.py で 作りなおしたあとにも 呼ばれる。
#   使い方: python3 tools/map2_hand.py
import json, os, re
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
P = os.path.join(ROOT, 'native', 'app', 'map2data.js')
H = json.load(open(os.path.join(ROOT, 'tools', 'map2_hand.json'), encoding='utf-8'))
s = open(P, encoding='utf-8').read()
m = re.search(r'globalThis\.MAP2 = (\{.*\});', s, re.S)
data = json.loads(m.group(1))
legs = data['sets'][H['set']]['legs']
for k, v in H['legs'].items():
    legs[int(k)] = v
for i in range(1, len(legs)):  # 前の区間の終わり = つぎの区間のはじまり(街の位置)
    legs[i][0] = legs[i - 1][-1]
s = s[:m.start(1)] + json.dumps(data, separators=(',', ':'), ensure_ascii=True) + s[m.end(1):]
open(P, 'w', encoding='utf-8').write(s)
print('map2data.js: set', H['set'], 'legs', sorted(int(k) for k in H['legs']))
