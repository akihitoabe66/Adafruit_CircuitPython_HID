#!/usr/bin/env python3
# 勉強の声(はじめの おはなし 各ページの1行目 = sh_0〜sh_5 / 「目標と進めかた」の1行目 = gd_0)を、音量をそろえて audio/yk/<名前>.mp3 にし、manifest に v:<名前> で登録する
# 使い方: python3 tools/add_study_voice.py <wav> <名前>   (add_quiz_voice.py と同じ処理: 頭と尾の無音を切らずに、音量を平均 -16.5dB にそろえ、先頭に0.3秒の無音を足す)
import sys, subprocess, json, re, os
w, nm = sys.argv[1:3]; R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
r = subprocess.run(['ffmpeg', '-v', 'info', '-i', w, '-af', 'volumedetect', '-f', 'null', '-'], capture_output=True, text=True).stderr
mv = float(re.search(r'mean_volume: (-?[\d.]+)', r).group(1))
subprocess.run(['ffmpeg', '-y', '-v', '0', '-i', w, '-af', 'silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.01,areverse,silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.03,areverse,volume=%sdB,alimiter=limit=0.9,adelay=300:all=1' % (-16.5 - mv), '-ar', '44100', '-ac', '1', '-b:a', '96k', os.path.join(R, 'audio/yk/%s.mp3' % nm)], check=True)
mp = os.path.join(R, 'audio/yk/manifest.json'); m = json.load(open(mp)); m['v:' + nm] = '%s.mp3' % nm; json.dump(m, open(mp, 'w'), ensure_ascii=False)
print('ok', nm)
