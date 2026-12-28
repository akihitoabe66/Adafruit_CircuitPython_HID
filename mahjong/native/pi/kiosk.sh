#!/bin/sh
# 家電のように使うための起動スクリプト(電源を入れる → ゲーム、 ゲームを終了 → コンセントを抜く)。
#   ・ゲームが始まるまで、文字(コマンド)は見せず、「ゲーム起動中」の絵だけを出す
#   ・ゲームを終えたら「終了の準備中」→(書きこみが終わったら)「コンセントを抜いてもいいよ」の絵を出す(コマンドの画面には戻らない)
# 更新・保守のとき: ゲーム中に Ctrl+Q を押すと、ふつうのコマンド画面に戻る(メニューの「終了」は、抜く画面)。
# 常にコマンド画面にしたいとき(開発): セーブの置き場に DEV という名前の空のファイルを作る  touch /boot/firmware/mjdata/DEV
D="$(cd "$(dirname "$0")/../.." && pwd)"; SP="$D/native/pi/splash"

# セーブの置き場: SDカードの boot の領域(Windowsからも見える所)。 OSを読みとり専用にしても、ここには書ける
for b in /boot/firmware /boot; do [ -d "$b" ] && BOOTMNT="$b" && break; done
trap '' INT QUIT TSTP   # Ctrl+C などで 途中で止まり、ゲームが 立ち上がりなおすのを ふせぐ(コマンド画面へ出る時に もどす)
if [ -n "$BOOTMNT" ]; then
  # 前の終了で「書きこみ禁止」にしたまま 立ち上がりなおした時は、書けるように もどす(そのままだと 成績が 残らない)
  grep -q " $BOOTMNT [^ ]* ro[, ]" /proc/mounts && sudo -n mount -o remount,rw "$BOOTMNT" 2>/dev/null
  MJ_DATA="$BOOTMNT/mjdata"; mkdir -p "$MJ_DATA" 2>/dev/null || sudo mkdir -p "$MJ_DATA"
  # 前の save.json(ゲームのフォルダにあった設定・成績)を、はじめの1回だけ引っ越し
  [ -f "$MJ_DATA/save.json" ] || { [ -f "$D/save.json" ] && cp "$D/save.json" "$MJ_DATA/save.json"; }
  export MJ_DATA
fi
if [ -n "$MJ_NOAUTO" ] || [ -e "$MJ_DATA/DEV" ]; then DEV=1; fi
# 時計: ラズパイには 電池の時計がなく、Wi-Fiが ないと 起動のたびに 昔の日付へ もどる(読みとり専用のとき)。 さいごに保存した時刻より 前なら、そこまで進める
if [ -f "$MJ_DATA/save.json" ]; then t=$(stat -c %Y "$MJ_DATA/save.json" 2>/dev/null || echo 0); [ "$(date +%s)" -lt "$t" ] && sudo -n date -s "@$t" >/dev/null 2>&1; fi
# 記録: 故障のとき(異常終了)だけ。 起動・終了の印は、ゲームの「記録を取る」が オンのときだけ
ev() { [ -n "$MJ_DATA" ] || return 0; case "$1" in boot-start|game-exit-normal) [ -e "$MJ_DATA/diag" ] || return 0;; esac; f="$MJ_DATA/events.log"; [ -f "$f" ] && [ "$(wc -c < "$f")" -gt 65536 ] && mv -f "$f" "$f.old"; echo "up$(cut -d. -f1 /proc/uptime)s $(date '+%F %T') $*" >> "$f" 2>/dev/null; }
ev boot-start

show() { pkill -x fbi 2>/dev/null; [ -f "$1" ] && command -v fbi >/dev/null 2>&1 && (sudo -n fbi -T 1 -d /dev/fb0 -noverbose -a "$1" >/dev/null 2>&1 &); }
# fbi は キーボードの入り口(tty1)も つかむので、ゲームや コマンド画面の前に、本当に 止まるまで 待つ(残っていると、Ctrl+Q のあと キーボードが 効かなくなる おそれ)
hide() { sudo -n pkill -x fbi 2>/dev/null; n=0; while pgrep -x fbi >/dev/null 2>&1 && [ $n -lt 20 ]; do sleep 0.1; n=$((n+1)); [ $n -eq 10 ] && sudo -n pkill -9 -x fbi 2>/dev/null; done; [ "$(cat /sys/class/tty/tty0/active 2>/dev/null)" = tty8 ] && chvt 1 2>/dev/null; return 0; }
# 出したばかりの fbi が 動きだすまで待つ(動きだす前に hide すると、止めそこねて ゲームの裏に残る)。 fbi が無ければ すぐ進む
up() { command -v fbi >/dev/null 2>&1 || return 0; n=0; while ! pgrep -x fbi >/dev/null 2>&1 && [ $n -lt 40 ]; do sleep 0.1; n=$((n+1)); done; return 0; }
# コマンド画面の前に、キーボードと 端末の設定を ふつうに もどす(3 = K_UNICODE、 0 = 文字の画面、 VT の切りかえは 自動)
kbdfix() { python3 -c '
import fcntl
f = open("/dev/tty", "rb+", buffering=0)
for req, arg in ((0x4B45, 3), (0x4B3A, 0), (0x5602, bytes(8))):
    try: fcntl.ioctl(f, req, arg)
    except OSError: pass
' 2>/dev/null; stty sane 2>/dev/null; return 0; }

[ -z "$DEV" ] && { trap 'printf "\033]R\033[?25h"' EXIT; sh "$D/native/pi/vt_black.sh" - 0e3c2c; pgrep -x fbi >/dev/null 2>&1 || { show "$SP/booting.png"; up; }; }   # 起動の最初に出した絵(mj-splash)が 出ていれば、そのまま使う

# ゲームを起動(途中で落ちたら、2回まで やり直す)
[ -z "$DISPLAY" ] && [ -z "$WAYLAND_DISPLAY" ] && export SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-kmsdrm}
OUT=/dev/shm/mj_out.txt; : 2>/dev/null >"$OUT" || OUT=/dev/null
try=0
while :; do
  hide
  # ゲームが出す確認の文字(audio: ok など)は、画面に一瞬 見えてしまうので、メモリの上のファイルへ(開発用の印 DEV の時だけ 画面へ)
  if [ -n "$DEV" ]; then MJ_KIOSK=1 "$D/native/app/mj" "$D"; rc=$?
  else MJ_KIOSK=1 "$D/native/app/mj" "$D" >"$OUT" 2>&1; rc=$?; fi
  [ $rc -ne 0 ] && ev "game-exit rc=$rc"
  [ $rc -ge 128 ] && [ $try -lt 2 ] && { try=$((try+1)); show "$SP/booting.png"; up; sleep 1; continue; }
  break
done
# Ctrl+Q(終了コード10)・開発用の印(DEV)のときは、更新などのために、ふつうのコマンド画面へ戻る
if [ -n "$DEV" ] || [ $rc -eq 10 ]; then
  trap - INT QUIT TSTP; hide; kbdfix; printf '\033]R\033[?25h\033[2J\033[H'
  echo "== 更新・保守用の画面です(Ctrl+Q で出てきました) =="
  echo "  ゲームを更新する:  sh $D/native/pi/update.sh      (終わると自動で再起動します)"
  echo "  そのまま遊びに戻る: sudo reboot"
  cd "$D" 2>/dev/null; exec "${SHELL:-/bin/bash}"
fi

# 終了: 書きこみを終えて、安全にしてから、「抜いてください」
ev game-exit-normal
show "$SP/shutting.png"
sync; sleep 2; sync
if [ -n "$BOOTMNT" ]; then
  i=0; while [ $i -lt 8 ]; do sudo -n mount -o remount,ro "$BOOTMNT" 2>/dev/null && break; i=$((i+1)); sleep 1; done   # セーブの領域を「書きこみ禁止」にしておく(このあと いつ抜いても壊れない)
fi
# 声の用意(1〜2秒かかる)を 先にしておき、絵が出た時に「コンセントを抜いてもいいよ」と言う。 ここから先は、いつ抜かれても安全
GO="/dev/shm/mj_say_go.$$"
"$D/native/app/mj" "$D" --say audio/yk/v_unplug.mp3 --wait "$GO" >/dev/null 2>&1 & SAY=$!
sleep 2
: > "$GO"
show "$SP/unplug.png"
wait $SAY
# 言いおわってから、OLED・ブザー(終了のメロディ)に「抜いてよい」を知らせる
printf 'scene=EXIT\npose=calm\nmsg=UNPLUG OK\n' > "${MJ_OLED_FILE:-/dev/shm/mj_oled.txt}" 2>/dev/null
# 「抜いてください」の絵は 5分 出しておく(もう いつ抜いても安全)。 抜かれなければ、Raspberry Pi 本体も きちんと終了させる(画面は 消える)。 終了させたくないときは、セーブの置き場に NOHALT という名前の空のファイルを作る
if [ -z "$MJ_DATA" ] || [ ! -e "$MJ_DATA/NOHALT" ]; then sleep 300; sudo -n systemctl poweroff 2>/dev/null || sudo -n poweroff 2>/dev/null; fi
while :; do sleep 3600; done     # ここで止まる(コマンドの画面には、戻らない)
