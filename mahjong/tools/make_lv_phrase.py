#!/usr/bin/env python3
# 級の認定の声(1・6・8・10級)の全文を、録音した「数字+っ」の声(いっ / ろっ / はっ / じゅっ)と 「きゅうになりました」(lv_kyu)から作って、登録する。
#   python3 tools/make_lv_phrase.py <「いっ」などの wav> <級の数字 1|6|8|10> [間(ミリ秒) 既定70]
# やること: 録音の頭と尾の無音を切る → 声の大きさを lv_kyu にそろえる → 間をあけて lv_kyu をつなぐ → tools/dan_src/voice_lv_<N>.wav に保存 → add_quiz_voice.py で lv_<N> として登録
# 登録すると、ゲームは その声(v:lv_<N>)を優先して鳴らす(JSの変更は いらない)
import json, os, subprocess, sys, wave
import numpy as np

R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
SR = 44100
src, num = sys.argv[1], int(sys.argv[2]); gap = (int(sys.argv[3]) if len(sys.argv) > 3 else 70) / 1000.0


def load(f):
    r = subprocess.run(['ffmpeg', '-v', 'error', '-i', f, '-f', 'f32le', '-ac', '1', '-ar', str(SR), '-'], capture_output=True, check=True)
    return np.frombuffer(r.stdout, dtype=np.float32).copy()


def frames(x, ms=10):
    w = int(SR * ms / 1000); return np.array([np.sqrt(np.mean(x[i:i + w] ** 2)) for i in range(0, len(x) - w, w)])


def loud(x):  # 声の大きさ: 20ms ごとの音の大きさのうち、大きい方(上位1/3)の 平均
    e = np.sort(frames(x, 20)); return float(np.mean(e[-max(1, len(e) // 3):]))


mp = os.path.join(R, 'audio/yk/manifest.json'); m = json.load(open(mp))
kyu = load(os.path.join(R, 'audio/yk', m['v:lv_kyu']))
x = load(src)
e = frames(x); th = e.max() * 0.08; idx = np.where(e > th)[0]
a = max(0, (idx[0] - 1) * int(SR * 0.01)); b = min(len(x), (idx[-1] + 2) * int(SR * 0.01))  # 声のある所だけ(前に10ms・後ろに20msの余白)
x = x[a:b].copy(); k = int(SR * 0.012); x[-k:] *= np.linspace(1, 0, k); k = int(SR * 0.004); x[:k] *= np.linspace(0, 1, k)  # 切り口のプチッを防ぐ
x *= loud(kyu) / loud(x)  # lv_kyu と 声の大きさをそろえる
out = np.concatenate([x, np.zeros(int(SR * gap), dtype=np.float32), kyu])
wav = os.path.join(R, 'tools/dan_src/voice_lv_%d.wav' % num)
out = np.clip(out, -0.95, 0.95); w = wave.open(wav, 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((out * 32767).astype('<i2').tobytes()); w.close()
print('prefix %.3fs gap %dms total %.2fs -> %s' % (len(x) / SR, round(gap * 1000), len(out) / SR, os.path.relpath(wav, R)))
subprocess.run([sys.executable, os.path.join(R, 'tools/add_quiz_voice.py'), wav, 'lv_%d' % num], check=True)
