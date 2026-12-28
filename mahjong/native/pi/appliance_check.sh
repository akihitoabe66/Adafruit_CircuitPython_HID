#!/bin/sh
# いまの本体の状態を 1画面で見る(見るだけ。 何も変えない)。 使い方: sh native/pi/appliance_check.sh
D="$(cd "$(dirname "$0")/../.." && pwd)"; B=/boot/firmware; [ -d "$B" ] || B=/boot
yn() { if [ "$2" = 0 ]; then echo "OK  $1"; else echo "NG  $1"; fi; }
echo "== 麻雀の本体の状態 =="
. /etc/os-release 2>/dev/null; echo "OS: ${PRETTY_NAME:-?} / 版: $(git -C "$D" log -1 --format=%h 2>/dev/null)"
[ ! "$D/native/app/main.c" -nt "$D/native/app/mj" ] 2>/dev/null; yn "ゲームの組み立てが 新しい" $?
n=0; for f in "$D"/native/pi/*.py; do P="/usr/local/bin/$(basename "$f")"; [ ! -f "$P" ] || cmp -s "$f" "$P" || n=1; done; yn "コントローラー・ブザーの部品が 新しい" $n
grep -q "native/pi/kiosk.sh" "$HOME/.bash_profile" 2>/dev/null; yn "コンセントを入れると ゲームが始まる" $?
grep -q "quiet" "$B/cmdline.txt" 2>/dev/null; yn "起動中の文字を 隠す" $?
grep -q "Type=forking" /etc/systemd/system/mj-splash.service 2>/dev/null && [ -f /etc/systemd/system/getty@tty1.service.d/mahjong.conf ]; yn "ログインの文字を 隠す" $?
[ -d "$B/mjdata" ] && [ -w "$B/mjdata" ]; yn "セーブの領域に 書ける" $?
grep -q " $B vfat rw" /proc/mounts; yn "セーブが SDカードに 残る (SAVE on SD card)" $?
grep -q "^overlay.* / " /proc/mounts; yn "OSが 読みとり専用" $?
[ ! -e "$B/mjdata/diag" ] && [ ! -e "$HOME/mjdata/diag" ]; yn "調査用の記録は オフ" $?
[ "$(wc -l < /proc/swaps)" -gt 1 ]; yn "メモリの予備が ある ($(awk 'NR>1{print $1}' /proc/swaps | tr '\n' ' '))" $?
awk '/MemTotal|MemAvailable/{printf "%s %dMB  ",$1,$2/1024}END{print ""}' /proc/meminfo
for f in "$B/mjdata/save.json" "$D/save.json"; do [ -f "$f" ] && echo "成績: $(date -r "$f" '+%m/%d %H:%M')  $(wc -c < "$f")バイト  $f"; done; true
