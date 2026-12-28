#!/bin/sh
# 読みとり専用をやめる(設定の変更をするとき)。 再起動したあと、普通に書きこめます。 終わったら readonly_on.sh でまた読みとり専用に。
# (メモリの予備は 圧縮方式の まま。 遊ぶのに 差しつかえは ありません)
sudo raspi-config nonint disable_overlayfs
echo "やめました。 sudo reboot で再起動してください。"
