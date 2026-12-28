#!/bin/sh
# ゲームを最新にする。 これ1本で: git pull → 変わっていれば ゲームの組み立て(build)・コントローラーやブザーの部品 → 再起動。
# OSが読みとり専用(readonly_on.sh のあと)でも、そのまま できる。
# 使い方: ゲーム中に Ctrl+Q → コマンド画面で  sh ~/Adafruit_CircuitPython_HID/mahjong/native/pi/update.sh
main() {
D="$(cd "$(dirname "$0")/../.." && pwd)"; REPO="$(git -C "$D" rev-parse --show-toplevel)"
LOWER=""
for m in /media/root-ro /mnt/root-ro; do grep -q " $m " /proc/mounts && LOWER="$m" && break; done
R="$LOWER$REPO"; SUB="${D#"$REPO"}"; G="$R$SUB"
if [ -n "$LOWER" ]; then
  echo "読みとり専用のOSです。 元のディスク($LOWER)を、いっとき書きこみ可にして更新します。"
  sudo mount -o remount,rw "$LOWER" || { echo "書きこみ可にできませんでした(readonly_off.sh を試してください)"; exit 1; }
fi
OLD="$(git -C "$R" rev-parse HEAD 2>/dev/null)"; git -C "$R" pull; rc=$?
if [ $rc -eq 0 ]; then
  CH=""; git -C "$R" diff --quiet "$OLD" HEAD -- "$G/native/app/main.c" "$G/native/app/video.h" "$G/native/app/build.sh" 2>/dev/null || CH=1   # 時計が 古いままでも、中身が変わったら 必ず 組み立てる
  if [ -n "$CH" ] || [ ! -x "$G/native/app/mj" ] || [ "$G/native/app/main.c" -nt "$G/native/app/mj" ] || [ "$G/native/app/video.h" -nt "$G/native/app/mj" ]; then echo "ゲームを組み立てます(数分かかります)…"; sh "$G/native/app/build.sh"; rc=$?; fi
  for f in "$G"/native/pi/*.py; do   # コントローラー・ブザー・OLED などの部品(入れてあるものだけ)
    P="$LOWER/usr/local/bin/$(basename "$f")"
    case "$P" in */oled_*) Q="$LOWER/usr/local/bin/mjoled.py";; *) Q="$P";; esac   # oled_*.py は mjoled.py が 使うので、いっしょに そろえる
    if [ -f "$Q" ] && ! cmp -s "$f" "$P"; then echo "部品を 新しくします: $(basename "$f")"; sudo install -m 755 "$f" "$P" || rc=1; fi
  done
fi
sync; [ -n "$LOWER" ] && sudo mount -o remount,ro "$LOWER"
[ $rc -eq 0 ] || { echo "更新が うまくいきませんでした。 上のメッセージを見てください(再起動はしません)。"; exit $rc; }
echo "更新できました。 5秒後に再起動します(やめるときは Ctrl+C)。"
sleep 5; sudo reboot
}
main "$@" # ぜんぶ読んでから 動かす(git pull で このファイル自身が 変わっても 大丈夫なように)
