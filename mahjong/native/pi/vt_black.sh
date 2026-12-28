#!/bin/sh
# コマンド画面の 16色を ぜんぶ黒にする(画面が切りかわる すき間に、文字や カーソルが 一瞬 見えるのを ふせぐ)。 もどすのは  printf '\033]R'
# 使い方: sh vt_black.sh [/dev/tty8]   (何も付けなければ いまの画面)
for c in 0 1 2 3 4 5 6 7 8 9 A B C D E F; do printf '\033]P%s000000' "$c"; done >"${1:-/dev/stdout}"
printf '\033[?25l\033[2J\033[H' >"${1:-/dev/stdout}"
