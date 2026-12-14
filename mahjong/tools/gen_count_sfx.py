#!/usr/bin/env python3
"""点数が「ピロピロピロ」と上がるときの効果音を作る(結果画面: 本場・供託が たされるとき)。
 count0〜3 = 短い「ピ」(ド・ミ・ソ・ド の4つ。 順に鳴らすと ピロピロ と上がっていく) / coin = 止まったときの「チャリン」。 出力: audio/sfx/*.wav"""
import numpy as np, wave, os
SR = 44100
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'audio', 'sfx')
def save(name, x, peak):
    x = x / (np.max(np.abs(x)) + 1e-9) * peak
    with wave.open(os.path.join(OUT, name + '.wav'), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((x * 32767).astype(np.int16).tobytes())
def tone(f, dur, tau, h2=0.0, att=0.003):
    n = int(SR * dur); t = np.arange(n) / SR
    x = np.sin(2 * np.pi * f * t) + h2 * np.sin(2 * np.pi * f * 2 * t)
    return x * np.minimum(1, t / att) * np.exp(-t / tau)
# ピ: ド6(1047) ミ6(1319) ソ6(1568) ド7(2093)。 ひとつ 約70ms。 耳に きつくならないよう、小さめ(0.35)
for i, f in enumerate([1047, 1319, 1568, 2093]):
    save('count%d' % i, tone(f, 0.07, 0.022, 0.2), 0.35)
# チャリン: 高い2音(ソ6 → ド7)を すこしずらして重ね、金属っぽい うわ音(2.76倍)を足す
n = int(SR * 0.55); y = np.zeros(n)
for f, d in [(1568, 0.0), (2093, 0.075)]:
    s = int(SR * d); t = np.arange(n - s) / SR
    y[s:] += (np.sin(2 * np.pi * f * t) + 0.35 * np.sin(2 * np.pi * f * 2.76 * t)) * np.minimum(1, t / 0.002) * np.exp(-t / 0.14)
save('coin', y, 0.6)
print('ok')
