#!/usr/bin/env python3
"""はじめの おはなしの 効果音を作る。 sad=「むずかしそう…」の しょんぼり(音程が すっと 下がる) / fanfare=さいごの「パッ・パッ・パカ・パーン♩」 / kira=金の★が付くときの「キラーン」。 出力: audio/sfx/*.wav"""
import numpy as np, wave, os
SR = 44100
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'audio', 'sfx')
def save(name, x, peak):
    x = x / (np.max(np.abs(x)) + 1e-9) * peak
    with wave.open(os.path.join(OUT, name + '.wav'), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((x * 32767).astype(np.int16).tobytes())
# しょんぼり: 560Hz → 300Hz へ 下がる、ゆるい音(約0.4秒)
dur = 0.4; n = int(SR * dur); t = np.arange(n) / SR
f = 560 - 260 * (t / dur) ** 0.9
ph = 2 * np.pi * np.cumsum(f) / SR
x = (np.sin(ph) + 0.2 * np.sin(2 * ph)) * np.minimum(1, t / 0.01) * np.exp(-t / 0.2)
save('sad', x, 0.4)
# ファンファーレ「パッ・パッ・パカ・パーン♩」: トランペットふうの音(倍音を たくさん)。 ソ・ソ・ド・ミ の短い4音のあと、 ソ+ド+ミの 和音を 長く(約1.5秒)
def trump(fr, ln, vib=0.0):
    n = int(SR * (ln + 0.25)); tt = np.arange(n) / SR
    f = fr * (1 + vib * np.sin(2 * np.pi * 5.5 * tt) * np.minimum(1, tt / 0.3))
    ph = 2 * np.pi * np.cumsum(f) / SR
    w = sum(np.sin(h * ph) / h ** 0.9 for h in range(1, 8))
    env = np.minimum(1, tt / 0.012) * np.where(tt < ln, 1.0, np.exp(-(tt - ln) / 0.07)) * np.exp(-tt / (ln * 2.2 + 0.4))
    return w * env
n = int(SR * 2.0); y = np.zeros(n)
for fr, d, ln, vib in [(392, 0.0, 0.10, 0), (392, 0.15, 0.10, 0), (523, 0.30, 0.09, 0), (659, 0.42, 0.09, 0), (784, 0.56, 0.9, 0.006), (1047, 0.56, 0.9, 0.006), (1319, 0.56, 0.9, 0.006)]:
    x = trump(fr, ln, vib); a = int(SR * d); y[a:a + len(x)] += x * (1.0 if d < 0.5 else 0.6)
save('fanfare', y, 0.45)
# キラーン: 高い「ピーン」に、 すこし おくれて 金属っぽい うわ音(2.76倍)と、 さらに高い音が かさなる(約0.8秒)
n = int(SR * 0.8); y = np.zeros(n)
for fr, d, tau, g in [(2637, 0.0, 0.16, 1.0), (3520, 0.05, 0.14, 0.7), (4699, 0.10, 0.12, 0.5)]:
    a = int(SR * d); tt = np.arange(n - a) / SR
    y[a:] += g * (np.sin(2 * np.pi * fr * tt) + 0.3 * np.sin(2 * np.pi * fr * 2.76 * tt)) * np.minimum(1, tt / 0.002) * np.exp(-tt / tau)
save('kira', y, 0.35)
print('ok')
