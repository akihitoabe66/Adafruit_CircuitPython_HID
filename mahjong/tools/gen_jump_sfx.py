#!/usr/bin/env python3
"""はじめの おはなし(2ページ目)で、生徒の牌が 階段を ジャンプするときの効果音「ぴょん」(audio/sfx/jump.wav)を作る。
 音程が すっと 上がる 短い音(約0.16秒)。 耳に きつくならないよう、小さめ(0.4)。"""
import numpy as np, wave, os
SR = 44100
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'audio', 'sfx')
dur = 0.16; n = int(SR * dur); t = np.arange(n) / SR
f = 420 + 560 * (t / dur) ** 0.8            # 420Hz → 980Hz へ 上がる
ph = 2 * np.pi * np.cumsum(f) / SR
x = np.sin(ph) + 0.25 * np.sin(2 * ph)
x *= np.minimum(1, t / 0.006) * np.exp(-t / 0.07)
x = x / np.max(np.abs(x)) * 0.4
with wave.open(os.path.join(OUT, 'jump.wav'), 'wb') as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((x * 32767).astype(np.int16).tobytes())
print('ok')
