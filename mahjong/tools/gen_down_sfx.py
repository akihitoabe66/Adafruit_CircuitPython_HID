"""「あなたの段位」で経験値が減るときの音「デ・レ・レ・デー」(ファゴット)を作る。 オリジナルの4つの音。
使い方: python3 tools/gen_down_sfx.py audio/sfx/down.wav   (要: sudo apt install fluidsynth fluid-soundfont-gm、numpy)
音源: FluidR3 GM(Frank Wen、MITライセンス)。 音の出る時刻 T は nui.js の RK_DN と同じ"""
import struct, subprocess, sys, tempfile, wave
import numpy as np
SF = '/usr/share/sounds/sf2/FluidR3_GM.sf2'; SR = 44100; PROG = 70  # 70=ファゴット
T = [0, .18, .36, .56]; NOTE = [58, 57, 56, 51]; LEN = [.155, .155, .155, .78]  # 半音ずつ下がる3つの音 → 低い音を まっすぐ伸ばす

def vl(n):
    b = [n & 127]; n >>= 7
    while n: b.append((n & 127) | 128); n >>= 7
    return bytes(b[::-1])

ev = [(0, bytes([0xC0, PROG])), (0, bytes([0xB0, 1, 0]))]  # 1めもり=1ミリ秒
for t, n, l in zip(T, NOTE, LEN): ev += [(int(t * 1000) + 20, bytes([0x90, n, 112])), (int((t + l) * 1000) + 20, bytes([0x80, n, 0]))]
ev.sort(key=lambda e: e[0]); d = b'\x00\xff\x51\x03' + struct.pack('>I', 500000)[1:]; last = 0
for t, e in ev: d += vl(t - last) + e; last = t
d += vl(900) + b'\xff\x2f\x00'
with tempfile.TemporaryDirectory() as td:
    open(td + '/a.mid', 'wb').write(b'MThd' + struct.pack('>IHHH', 6, 0, 1, 500) + b'MTrk' + struct.pack('>I', len(d)) + d)
    subprocess.run(['fluidsynth', '-ni', '-q', '-R', '0', '-C', '0', '-g', '0.8', '-r', str(SR), '-F', td + '/a.wav', SF, td + '/a.mid'], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    w = wave.open(td + '/a.wav'); x = np.frombuffer(w.readframes(w.getnframes()), '<i2').reshape(-1, 2).mean(1)
x = x[int(.02 * SR):][:int(1.75 * SR)].copy(); n = int(.25 * SR); x[-n:] *= np.linspace(1, 0, n)
x *= min(10 ** (-17 / 20) * 32767 / np.sqrt((x[:int(1.3 * SR)] ** 2).mean()), 10 ** (-4 / 20) * 32767 / np.abs(x).max())
with wave.open(sys.argv[1], 'wb') as o: o.setnchannels(1); o.setsampwidth(2); o.setframerate(SR); o.writeframes(x.astype('<i2').tobytes())
