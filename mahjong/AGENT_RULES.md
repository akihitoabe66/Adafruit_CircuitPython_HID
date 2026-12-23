# 開発チーム共通の決まり(麻雀ゲーム / Raspberry Pi Zero 2 W 版)

## ゲームと相手
- お年寄り向けの「シンプル操作 AI本格麻雀」。テレビにつなぎ、コントローラーで遊ぶ。
- 返事は日本語。やさしい言葉で、短く。
- はじめに読む: `DECISIONS.md`(決めたこと)、`DESIGN_SENIOR.md`(見た目のルール)、`native/TODO.md`(実機の確認待ち)。

## 進め方
- 見た目・声・音・動きが変わる修正と、診断の追加は、**先に画面の写真などの証拠を見せて、持ち主の「進めて」をもらう**。
- コミットとプッシュは、まとめ役(いつもの会話)だけが行う。チームの担当は行わない。
- 実機で確かめていないことは「PCで確認」と正直に書く。推測は推測と書く。
- 持ち主の個人情報(名前・メールなど)を、外部のサービスに送らない。
- 自分で起動したプログラムだけを止める。一時ファイルは、作業用の一時フォルダに置く。

## 場所
- Pi版の画面: `native/app/nui.js`(1行がとても長いので、grep で行を絞って読む)、`learn.js`、`stats.js`、`nsnd.js`(音)
- Pi版の土台: `native/app/main.c`(SDL2 + QuickJS)
- ルールとCPU: `js/*.js`。Pi版が読むのは `main.c` の `list[]` にあるファイルだけ。`js/ui.js` `main.js` `pad.js` `sfx.js` は旧ブラウザ版。
- Pi の設定: `native/pi/`

## Pi への反映
- `native/pi/update.sh` は `git pull` と再起動だけで、C は作り直さない。JS と素材だけで直せるなら、そちらを選ぶ。
- `main.c` を変えたら、Pi で `sh native/app/build.sh` が必要と必ず書く。

## PC での試し方(`mahjong/` で実行)
```
SDL_VIDEODRIVER=dummy MJ_NOSOUND=1 MJ_DATA=<空の一時フォルダ> MJ_SCRIPT=<試験.js> timeout 40 ./native/app/mj . > log 2>&1
```
- 出力はパイプにせず、ファイルに書く。
- `./native/app/mj` が無ければ `sh native/app/build.sh`(SDL2 などの開発ファイルが必要)。
- 試験.js では `setTimeout`、`__key('ok')`(起動から4.5秒より後)、`__S`(画面の状態)、`gfx.snap('画面.bmp')`(左上 1024×576 を切り出す)が使える。
- メモリ不足のふり: `const m0 = gfx.mem; gfx.mem = () => { const a = m0(); a[1] = 47; return a; };`
- PC は Pi よりずっと速い。時間の数字は、そのまま Pi に当てはめない。

## 知っている落とし穴
- `gfx.free(1)` で層(画面のキャッシュ)を捨てたら、必ず `S.lay = []`。忘れると、前の画面が残って固まったように見える。
- 画面が止まると、時間で動くアニメは飛んで見える。待ち時間(sleep)とアニメの時計がずれないか確かめる。
- 記録画面の「くわしく」欄は18文字で切れる。全文は `~/mjdata/events.log`(自動起動の実機は boot の `mjdata`)。
