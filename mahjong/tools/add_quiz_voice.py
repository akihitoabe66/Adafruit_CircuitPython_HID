#!/usr/bin/env python3
# クイズの出題の声(分野: eff def call ...)と、天下分け目の決戦のひとこと(tk_koumon / tk_ieyasu)・クイズ終了のひとこと(qe_perfect=全問正解)・級の認定の声(lv_kyu=「きゅう になりました」の後ろ半分 / lv_1 lv_6 lv_8 lv_10=「いっきゅう…」の全文)を追加する: python3 tools/add_quiz_voice.py <wav> <分野の英字(eff def call yaku wait score push riichi keep)>
# 音量をそろえ、先頭に0.3秒の無音を入れて、audio/yk/q_<分野>.mp3 にし、manifest に v:q_<分野> で登録する
import sys, subprocess, json, re, os
w, en = sys.argv[1:3]; R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
r = subprocess.run(['ffmpeg', '-v', 'info', '-i', w, '-af', 'volumedetect', '-f', 'null', '-'], capture_output=True, text=True).stderr
if en.startswith('lv_'):   # 数字の声につなげる短い声: 先に頭と尾の無音を切ってから 音量をはかる(無音ぶんで 小さく はかれないように)
    import tempfile; tw = os.path.join(tempfile.gettempdir(), 'lv_trim.wav')
    subprocess.run(['ffmpeg', '-y', '-v', '0', '-i', w, '-af', 'silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.01,areverse,silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.03,areverse', tw], check=True); w = tw
    r = subprocess.run(['ffmpeg', '-v', 'info', '-i', w, '-af', 'volumedetect', '-f', 'null', '-'], capture_output=True, text=True).stderr
mv = float(re.search(r'mean_volume: (-?[\d.]+)', r).group(1))
subprocess.run(['ffmpeg', '-y', '-v', '0', '-i', w, '-af', ('silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.01,areverse,silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.03,areverse,' if en.startswith('lv_') else '') + 'volume=%sdB,alimiter=limit=0.9,' % (-16.5 - mv) + ('afade=t=in:d=0.004' if en.startswith('lv_') else 'adelay=300:all=1'), '-ar', '44100', '-ac', '1', '-b:a', '96k', os.path.join(R, 'audio/yk/%s.mp3' % (en if en.startswith(('tk_', 'qe_', 'lv_')) else 'q_' + en))], check=True)
mp = os.path.join(R, 'audio/yk/manifest.json'); m = json.load(open(mp)); m[('v:' + en) if en.startswith(('tk_', 'qe_', 'lv_')) else ('v:q_' + en)] = ('%s.mp3' % en) if en.startswith(('tk_', 'qe_', 'lv_')) else ('q_%s.mp3' % en); json.dump(m, open(mp, 'w'), ensure_ascii=False)
print('ok', en)
