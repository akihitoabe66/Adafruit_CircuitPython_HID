#!/bin/sh
# OSを読みとり専用にする(第2段階)。 コンセントを急に抜いても、OSは壊れません。
# 書きこみは、メモリの上だけ(再起動で消える)。 セーブ(成績・設定)は、boot の mjdata に書くので、残ります。
# 先に appliance_on.sh → 再起動 を済ませて、動くことを確かめてから実行してください。
# このあとの ゲームの更新は  sh native/pi/update.sh  (読みとり専用のままで できます)。 やめるとき:  sh native/pi/readonly_off.sh
set -e
BOOT=/boot/firmware; [ -d "$BOOT" ] || BOOT=/boot
D="$(cd "$(dirname "$0")/../.." && pwd)"
ng() { echo "NG: $1"; echo "  読みとり専用には していません。 (read-only is NOT set)"; exit 1; }
# 1) 成績が残らない・起動しない ことに ならないか、先に確かめる
grep -q "native/pi/kiosk.sh" "$HOME/.bash_profile" 2>/dev/null || ng "先に  sh native/pi/appliance_on.sh  と 再起動を してください。"
T="$BOOT/mjdata/.mjtest"; ( : > "$T" ) 2>/dev/null && rm -f "$T" || ng "セーブの領域($BOOT/mjdata)に 書けません。 appliance_on.sh のあと、再起動しましたか?"
[ -f "$BOOT/mjdata/save.json" ] || ng "セーブの領域に 成績(save.json)が ありません。 一度 ゲームを 起動して 終了してから、もう一度 実行してください。"
[ -x "$D/native/app/mj" ] && [ ! "$D/native/app/main.c" -nt "$D/native/app/mj" ] || ng "ゲームの組み立てが 古いままです。 先に  sh native/app/build.sh  をしてください。"
# 部品(overlayroot)は 先に入れて、入ったことを 確かめる(raspi-config は、取れなくても 設定だけ してしまう)
has() { dpkg-query -W -f='${Status}' overlayroot 2>/dev/null | grep -q "ok installed"; }
has || sudo apt-get install -y --no-install-recommends overlayroot || { sudo apt-get update; sudo apt-get install -y --no-install-recommends overlayroot; } || true
has || ng "部品 overlayroot を 入れられませんでした。 Wi-Fi を確かめて、時間をおいて もう一度 (overlayroot install failed. check Wi-Fi and run again)"
# 2) メモリの予備(スワップ): SDカードのファイルは 読みとり専用では使えないので、メモリを圧縮して使う方式(zram)にする
if [ -d /etc/rpi/swap.conf.d ] || [ -f /etc/rpi/swap.conf ]; then
  sudo mkdir -p /etc/rpi/swap.conf.d; printf '[Main]\nMechanism=zram\n' | sudo tee /etc/rpi/swap.conf.d/90-mahjong.conf >/dev/null
else
  sudo systemctl disable --now dphys-swapfile 2>/dev/null || true
  if ! grep -q zram /proc/swaps; then
    sudo tee /etc/systemd/system/mj-zram.service >/dev/null <<'U'
[Unit]
Description=Mahjong compressed swap in memory
DefaultDependencies=no
After=local-fs.target
Before=basic.target
[Service]
Type=oneshot
RemainAfterExit=yes
ExecStart=/bin/sh -c 'modprobe zram num_devices=1 && echo 256M > /sys/block/zram0/disksize && mkswap /dev/zram0 && swapon -p 100 /dev/zram0'
[Install]
WantedBy=sysinit.target
U
    sudo systemctl daemon-reload; sudo systemctl enable mj-zram.service
  fi
fi
# 3) OSの記録(journal)を、メモリの上に 少しだけ(たまり続けると、ゲームのメモリが減る)
sudo mkdir -p /etc/systemd/journald.conf.d; printf '[Journal]\nStorage=volatile\nRuntimeMaxUse=4M\nForwardToSyslog=no\n' | sudo tee /etc/systemd/journald.conf.d/mahjong.conf >/dev/null
# 4) 読みとり専用にする
sudo raspi-config nonint enable_overlayfs || ng "読みとり専用の設定が うまくいきませんでした。"
grep -q "overlayroot=tmpfs\|boot=overlay" "$BOOT/cmdline.txt" || ng "読みとり専用の設定が 入りませんでした。"
sync
echo "OK: 設定しました。 sudo reboot で再起動すると、読みとり専用になります。"
echo "  再起動のあと  sh native/pi/appliance_check.sh  で 確かめられます。"
