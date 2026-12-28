#!/bin/sh
# appliance_on.sh で変えた設定を、元に戻す(起動の文字・自動起動・早い絵)。 読みとり専用も使っていたら、先に readonly_off.sh。
BOOT=/boot/firmware; [ -f "$BOOT/cmdline.txt" ] || BOOT=/boot
[ -f "$BOOT/cmdline.txt.mjbak" ] && sudo cp "$BOOT/cmdline.txt.mjbak" "$BOOT/cmdline.txt"
[ -f "$BOOT/config.txt.mjbak" ]  && sudo cp "$BOOT/config.txt.mjbak" "$BOOT/config.txt"
[ -f /etc/fstab.mjbak ] && sudo cp /etc/fstab.mjbak /etc/fstab
# 成績・設定・つづきを、ふつうの置き場へ写しもどす(遊んでいたのは セーブの領域の方なので、時刻は 見ない。 前からあった方は .before に残す)
D="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$HOME/mjdata"
back() { [ -f "$1" ] || return 0; if ! cmp -s "$1" "$2"; then [ -f "$2" ] && cp -p "$2" "$2.before"; cp -p "$1" "$2" && echo "写しもどしました: $(basename "$2")"; fi; }
back "$BOOT/mjdata/save.json" "$D/save.json"
for f in "$BOOT"/mjdata/save_*.json; do back "$f" "$HOME/mjdata/$(basename "$f")"; done
sudo systemctl disable mj-splash.service 2>/dev/null; sudo rm -f /etc/systemd/system/mj-splash.service
sudo rm -f /etc/sudoers.d/mahjong /etc/systemd/system/getty@tty1.service.d/mahjong.conf
sed -i '/# mahjong-autostart/,/# \/mahjong-autostart/d' "$HOME/.bash_profile"
echo "元に戻しました。 sudo reboot で再起動してください。"
