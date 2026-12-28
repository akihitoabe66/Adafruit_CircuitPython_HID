#!/bin/sh
# 「コンセントを入れるだけで遊べる」設定にする(第1段階: 起動中の文字を隠す・ゲームを自動起動・終了の画面)。
# 読みとり専用(コンセントを急に抜いても壊れない)にするのは、第2段階:  sh native/pi/readonly_on.sh
# 元に戻す:  sh native/pi/appliance_off.sh
# 試験用に、書きかえる場所を変えられる: MJ_BOOT=/tmp/xx(cmdline.txt と config.txt の場所) MJ_FSTAB=/tmp/fstab
set -e
[ "$(id -u)" != 0 ] || { echo "sudo を付けずに実行してください: sh native/pi/appliance_on.sh"; exit 1; }
D="$(cd "$(dirname "$0")/../.." && pwd)"
BOOT="${MJ_BOOT:-/boot/firmware}"; [ -f "$BOOT/cmdline.txt" ] || BOOT=/boot
FSTAB="${MJ_FSTAB:-/etc/fstab}"; SUDO=""; [ -n "$MJ_BOOT" ] || SUDO="sudo"
[ -f "$BOOT/cmdline.txt" ] || { echo "cmdline.txt が見つかりません($BOOT)"; exit 1; }

echo "1) 画面にコマンドを出さない設定(起動の文字を隠す)"
[ -f "$BOOT/cmdline.txt.mjbak" ] || $SUDO cp "$BOOT/cmdline.txt" "$BOOT/cmdline.txt.mjbak"
[ -f "$BOOT/config.txt.mjbak" ]  || $SUDO cp "$BOOT/config.txt" "$BOOT/config.txt.mjbak"
L="$(cat "$BOOT/cmdline.txt" | tr -d '\n')"
L="$(printf '%s' "$L" | sed 's/ *console=tty1//g')"
for w in console=tty3 quiet loglevel=0 logo.nologo vt.global_cursor_default=0 systemd.show_status=0 plymouth.enable=0; do
  case " $L " in *" $w "*) ;; *) L="$L $w";; esac
done
printf '%s\n' "$L" | $SUDO tee "$BOOT/cmdline.txt" >/dev/null
grep -q '^disable_splash=1' "$BOOT/config.txt" || printf '\ndisable_splash=1\nboot_delay=0\n' | $SUDO tee -a "$BOOT/config.txt" >/dev/null

echo "2) セーブの領域(boot)に、ゲームが書けるようにする(ふつうは root しか書けない)。 書いたらすぐ SDカードへ送る(flush)"
BL() { grep -E '^[^#].*[[:space:]]/boot(/firmware)?[[:space:]]+vfat[[:space:]]' "$FSTAB"; }
if [ -f "$FSTAB" ]; then
  [ -f "$FSTAB.mjbak" ] || $SUDO cp "$FSTAB" "$FSTAB.mjbak"
  for o in flush "uid=$(id -u)" "gid=$(id -g)"; do
    BL | grep -q "${o%%=*}" || $SUDO sed -i -E "/^[^#].*[[:space:]]\/boot(\/firmware)?[[:space:]]+vfat[[:space:]]/ s/(vfat[[:space:]]+)([^[:space:]]+)/\1\2,$o/" "$FSTAB"
  done
  BL | grep -q "uid=" || { echo "セーブの領域の設定ができませんでした($FSTAB)。 ここで止めます。"; exit 1; }
fi

echo "3) いまの成績・設定・つづきを、セーブの領域へ写す(新しいものだけ。 前からあった方は old フォルダに残す。 元のファイルは消さない)"
N="$BOOT/mjdata"; $SUDO mkdir -p "$N"; H="${MJ_HOMEDATA:-$HOME/mjdata}"
for f in "$D/save.json" "$H"/save_*.json; do
  [ -f "$f" ] || continue; b="$(basename "$f")"
  if [ ! -f "$N/$b" ] || [ "$f" -nt "$N/$b" ]; then
    [ -f "$N/$b" ] && $SUDO mkdir -p "$N/old" && $SUDO cp "$N/$b" "$N/old/$b"
    $SUDO cp --preserve=timestamps "$f" "$N/$b" && cmp -s "$f" "$N/$b" && echo "   写しました: $b" || { echo "   $b を写せませんでした。 ここで止めます。"; exit 1; }
  fi
done
$SUDO rm -f "$H/diag" "$N/diag"; echo "   調査用の記録は オフにしました(ゲームの 設定→ログファイル で いつでも オンにできます)"

if [ -z "$MJ_BOOT" ]; then
  echo "4) 必要なもの(fbi: 絵を全画面に出す)と、ログインの文字を消す"
  # おまけの部品(印刷用など)は 入れない: 要らないものが 取れずに 止まることがある。 だめなら、部品の一覧を新しくして もう1回
  command -v fbi >/dev/null 2>&1 || sudo apt-get install -y --no-install-recommends fbi || { sudo apt-get update; sudo apt-get install -y --no-install-recommends fbi; } || { echo "NG: fbi を入れられませんでした。 Wi-Fi を確かめて、もう一度 実行してください (fbi install failed. check Wi-Fi and run again)"; exit 1; }
  touch "$HOME/.hushlogin"
  sudo raspi-config nonint do_boot_behaviour B2          # 起動時はコンソールで自動ログイン(デスクトップなし)
  sudo usermod -aG video,render,input "$USER" || true
  # 終了の絵・書きこみ禁止・電源を切る を、パスワードを聞かれずに できるように(これだけに かぎる)
  T="$(mktemp)"; printf '%s ALL=(root) NOPASSWD: /usr/bin/fbi, /usr/bin/pkill, /usr/bin/mount, /usr/bin/mkdir, /usr/bin/date, /usr/bin/systemctl poweroff\n' "$(id -un)" > "$T"
  sudo visudo -cf "$T" >/dev/null && sudo install -m 440 "$T" /etc/sudoers.d/mahjong; rm -f "$T"
  echo "5) 起動の最初に「ゲーム起動中」の絵を出す(OSが立ち上がってすぐ)"
  # fbi は 分身を残して 元が終わるので Type=forking(simple だと、絵が すぐ消されて ログインの文字が見える)。 文字の出る1番とは 別の画面(8番)に出し、ゲームが始まる時に 1番へ もどる
  sudo tee /etc/systemd/system/mj-splash.service >/dev/null <<EOT
[Unit]
Description=Mahjong boot splash
DefaultDependencies=no
After=local-fs.target
Before=getty@tty1.service

[Service]
Type=forking
ExecStartPre=/bin/sh -c 'i=0; while [ ! -e /dev/fb0 ] && [ \$\$i -lt 100 ]; do i=\$\$((i+1)); sleep 0.1; done'
ExecStartPre=-/bin/sh $D/native/pi/vt_black.sh /dev/tty8
ExecStart=/usr/bin/fbi -T 8 -d /dev/fb0 -noverbose -a $D/native/pi/splash/booting.png
StandardInput=null
StandardOutput=null
StandardError=null

[Install]
WantedBy=sysinit.target
EOT
  # 絵が出せなかった時の そなえ: 自動ログインの文字も 出さない
  sudo mkdir -p /etc/systemd/system/getty@tty1.service.d
  sudo tee /etc/systemd/system/getty@tty1.service.d/mahjong.conf >/dev/null <<EOT
[Service]
ExecStart=
ExecStart=-/sbin/agetty --autologin $(id -un) --skip-login --noissue --nonewline --noclear %I \$TERM
EOT
  sudo systemctl daemon-reload; sudo systemctl enable mj-splash.service >/dev/null 2>&1 || true
  echo "6) ログインしたら、ゲームを自動で起動する"
  P="$HOME/.bash_profile"; touch "$P"
  sed -i '/# mahjong-autostart/,/# \/mahjong-autostart/d' "$P"
  cat >> "$P" <<EOT

# mahjong-autostart
if [ "\$(tty)" = "/dev/tty1" ] && [ -z "\$MJ_NOAUTO" ]; then
  exec "$D/native/pi/kiosk.sh"
fi
# /mahjong-autostart
EOT
fi
echo
echo "OK: できました。 sudo reboot で再起動して、次を確かめてください:"
echo "  ・電源を入れてから、コマンドの文字が出ずに「ゲーム起動中」→ゲーム、になるか"
echo "  ・ゲームを終了すると「終了の準備中です」→「コンセントを抜いてもいいよ」になるか"
echo "(開発用に普通の画面へ戻りたいとき: touch /boot/firmware/mjdata/DEV を作る。 なおすとき: sh native/pi/appliance_off.sh)"
