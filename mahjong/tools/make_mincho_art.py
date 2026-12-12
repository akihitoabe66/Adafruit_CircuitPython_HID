#!/usr/bin/env python3
"""対局のはじまりの大きな文字(「東一局」「勝負!」)を、明朝体の絵にする。

なぜ絵か: 本体(Raspberry Pi)の文字は ゴシック1種類だけ。 明朝体は 本体の再ビルドも 字体ファイルの追加も いらないよう、
          使う字(12字)だけを 1字ずつ 透明な絵にして、 img/mincho/ に置く。 (シミュレーターも 同じ絵を使う)
出力:   img/mincho/y_XXXX.webp(黄色・東南西北 一二三四 局)  img/mincho/r_XXXX.webp(赤に白ぶち・勝 負 !)   XXXX は 文字コード(16進)
字体:   Noto Serif JP Black(SIL Open Font License 1.1。 文字の絵にして 使うことは 許されている)
        入手: npm pack @fontsource/noto-serif-jp  →  files/noto-serif-jp-*-900-normal.woff2 の うち 使う字を ふくむ ものを、
              fontTools で ttf にして(TTFont(f).flavor = None; save)、 --fonts に渡す
使い方: python3 tools/make_mincho_art.py --fonts '/path/to/ttf/nj_*.ttf' [--sheet 見本.png]
"""
import argparse
import glob
import os

from PIL import Image, ImageDraw, ImageFont, ImageFilter
from fontTools.ttLib import TTFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = 2.5            # 論理1pxあたりの 絵のpx(画面の拡大に 余裕を もたせる)
EM = 100           # 論理の 字の大きさ(この大きさで焼く。 実行時は 縮める)
EMPX = int(EM * S)  # 250px
PAD = 22           # ふちどりの ぶん(px)
CELL = EMPX + PAD * 2
YELLOW = [(255, 240, 150), (255, 214, 46), (240, 170, 20)]    # 上 → 中 → 下
RED = [(244, 72, 52), (226, 38, 30), (190, 20, 18)]
YELLOW_CHARS = '東南西北一二三四局'
RED_CHARS = '勝負!'


def load_fonts(pattern, size):
    fonts = []
    for f in sorted(glob.glob(pattern)):
        cm = TTFont(f).getBestCmap()
        fonts.append((set(cm.keys()), ImageFont.truetype(f, size)))
    return fonts


def pick(fonts, ch):
    for cps, ft in fonts:
        if ord(ch) in cps:
            return ft
    raise SystemExit('字体に ない字: ' + ch)


def gradient(h, stops):
    g = Image.new('RGB', (1, h))
    px = g.load()
    for y in range(h):
        t = y / max(1, h - 1)
        a, b, u = (stops[0], stops[1], t * 2) if t < 0.5 else (stops[1], stops[2], (t - 0.5) * 2)
        px[0, y] = tuple(int(a[i] + (b[i] - a[i]) * u) for i in range(3))
    return g


def glyph_mask(ch, ft, stroke=0):
    m = Image.new('L', (CELL, CELL), 0)
    d = ImageDraw.Draw(m)
    # 縦は 字体の行の中心(どの字も 同じ高さに そろう)、 横は その字の 見た目の中心を セルの中心に
    bb = d.textbbox((0, 0), ch, font=ft, anchor='mm')
    cx = (bb[0] + bb[2]) / 2
    d.text((CELL / 2 - cx, CELL / 2), ch, font=ft, fill=255, stroke_width=stroke, anchor='mm')
    return m


def render(ch, ft, kind):
    ink = glyph_mask(ch, ft, 0)
    if kind == 'y':   # 黄色の金文字: こい茶のふち + 内側の 細い 明るい線 + うすい影
        edge = glyph_mask(ch, ft, 5)
        out = Image.new('RGBA', (CELL, CELL), (0, 0, 0, 0))
        shadow = edge.filter(ImageFilter.GaussianBlur(3))
        out.paste(Image.new('RGBA', (CELL, CELL), (0, 0, 0, 150)), (3, 5), shadow)
        out.paste(Image.new('RGBA', (CELL, CELL), (58, 30, 0, 255)), (0, 0), edge)
        fill = gradient(CELL, YELLOW).resize((CELL, CELL)).convert('RGBA')
        out.paste(fill, (0, 0), ink)
        return out
    # 赤に白ぶち(これまでの「勝負!」と おなじ見え方): 白いふち(約3px・論理) + 外に うすい黒
    white = glyph_mask(ch, ft, 8)
    edge = glyph_mask(ch, ft, 11)
    out = Image.new('RGBA', (CELL, CELL), (0, 0, 0, 0))
    out.paste(Image.new('RGBA', (CELL, CELL), (20, 10, 10, 200)), (0, 0), edge)
    out.paste(Image.new('RGBA', (CELL, CELL), (255, 255, 255, 255)), (0, 0), white)
    fill = gradient(CELL, RED).resize((CELL, CELL)).convert('RGBA')
    out.paste(fill, (0, 0), ink)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--fonts', required=True, help='ttf の パターン(例: "/x/sm_*.ttf")')
    ap.add_argument('--sheet', help='見本の絵(黒地)を この名前で 書く')
    ap.add_argument('--no-save', action='store_true')
    a = ap.parse_args()
    fonts = load_fonts(a.fonts, EMPX)
    outdir = os.path.join(ROOT, 'img', 'mincho')
    os.makedirs(outdir, exist_ok=True)
    cells = {}
    for kind, chars in (('y', YELLOW_CHARS), ('r', RED_CHARS)):
        for ch in chars:
            im = render(ch, pick(fonts, ch), kind)
            cells[(kind, ch)] = im
            if not a.no_save:
                im.save(os.path.join(outdir, '%s_%04x.webp' % (kind, ord(ch))), quality=88, method=6, lossless=False, exact=True)
    if a.sheet:
        sheet = Image.new('RGBA', (CELL * 4 + 40, CELL * 2 + 30), (60, 70, 90, 255))
        for i, ch in enumerate('東一局'):
            sheet.alpha_composite(cells[('y', ch)], (10 + i * (EMPX - 20), 10))
        for i, ch in enumerate('勝負!'):
            sheet.alpha_composite(cells[('r', ch)], (10 + i * (EMPX - 20), CELL + 20))
        sheet.convert('RGB').save(a.sheet)


if __name__ == '__main__':
    main()
