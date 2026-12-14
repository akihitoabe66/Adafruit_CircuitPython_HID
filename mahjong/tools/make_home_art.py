#!/usr/bin/env python3
"""ホーム画面の新しい見た目(tools/home_src/mock.webp の絵を手本に)の 絵を作る。
  ※ 背景(img/home_bg.webp)は 新しい絵に 変えたので、 tools/make_home_bg.py で 作る(下の make_bg は 使わない)。
  出力: img/home_bg.webp(手本の背景。 ボタンなどの文字・枠は ぬりつぶして 消したもの。 ロゴは そのまま ふくむ)
        img/home/card_{play,quiz,study,set}_{n,s}.webp(右のボタン: n=ふだん / s=えらんでいる)
        img/home/pill{168,152,160}_{n,s}.webp(左下の 丸いボタン・幅ごと) / img/home/panel.webp(左の説明の枠)
        img/home/ic_*.webp(アイコン: 手本から 切りぬいた)
  使い方: python3 tools/make_home_art.py        (画面の大きさ 832x468 を 基準に、 2倍の細かさで 作る)"""
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
try:
    import cv2
except ImportError:
    cv2 = None
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
SRC = os.path.join(ROOT, 'tools', 'home_src', 'mock.webp')
OUT = os.path.join(ROOT, 'img', 'home')
os.makedirs(OUT, exist_ok=True)
mock = Image.open(SRC).convert('RGB')   # 1672x941
MW, MH = mock.size
SC = MW / 832.0                           # 手本の1画素 = 画面(832基準)の 1/SC

# ---------- 背景: 手本から ボタン・説明の枠・丸ボタンを ぬりつぶして 消す ----------
def make_bg():
    arr = np.array(mock)
    mask = np.zeros((MH, MW), np.uint8)
    def R(x0, y0, x1, y1, e=0):
        mask[max(0, y0 - e):min(MH, y1 + e), max(0, x0 - e):min(MW, x1 + e)] = 255
    R(868, 188, 1620, 352, 30)    # 麻雀をはじめる(まわりの 光も)
    R(872, 378, 1616, 518, 16)    # クイズ
    R(870, 536, 1618, 682, 16)    # 勉強
    R(930, 702, 1578, 800, 16)    # 設定
    R(108, 452, 590, 662, 12)     # 説明の枠
    R(44, 714, 634, 788, 12)      # 丸ボタン 上の段
    R(44, 806, 634, 880, 14)      # 丸ボタン 下の段(ゲーム終了の 金のふち)
    h, w = MH // 2, MW // 2
    small = cv2.resize(arr, (w, h), interpolation=cv2.INTER_AREA)
    sm = cv2.resize(mask, (w, h), interpolation=cv2.INTER_NEAREST)
    ip = cv2.inpaint(cv2.cvtColor(small, cv2.COLOR_RGB2BGR), sm, 9, cv2.INPAINT_TELEA)
    ip = cv2.cvtColor(ip, cv2.COLOR_BGR2RGB)
    # ぬりつぶした所は、ぼかして 自然に(ボケた背景のように)
    blur = cv2.GaussianBlur(ip, (0, 0), 6)
    ip = np.where(sm[..., None] > 0, blur, ip)
    up = cv2.resize(ip, (MW, MH), interpolation=cv2.INTER_CUBIC)
    m = cv2.GaussianBlur(mask.astype(np.float32) / 255.0, (0, 0), 5)[..., None]
    out = (arr * (1 - m) + up * m).astype(np.uint8)
    im = Image.fromarray(out).resize((1408, 792), Image.LANCZOS)
    im = shift_logo(im)   # ロゴを 左へ(説明の枠と 左はしを そろえる)
    im.save(os.path.join(ROOT, 'img', 'home_bg.webp'), quality=86, method=6)
    return im

# ---------- ロゴ(金の龍と「AI本格麻雀」)を 左へ ずらす ----------
LOGO_DX = 40   # 左へ ずらす 大きさ(1408x792 の画素。 画面(832基準)では 約24)。 左下の説明の枠と 左はしを そろえて、 バランスを よくする
def shift_logo(im, dx=LOGO_DX, box=(10, 0, 800, 360)):
    """ロゴは 背景の絵に 埋めこまれているので、 ロゴ(まわりの紺の雲ごと)の部分だけを 切りとって 左へ ずらす。
       もとの場所は、 ロゴの 金・白・赤の部分だけを 消して(まわりの 紺の雲で うめる)、 雲は そのまま のこす → 雲が すこし 横に のびるだけで 目だたない。"""
    a = np.array(im.convert('RGB')); H, W, _ = a.shape
    x0, y0, x1, y1 = box
    roi = a[y0:y1, x0:x1].copy()
    hsv = cv2.cvtColor(roi, cv2.COLOR_RGB2HSV)
    r, g, b = [roi[..., i].astype(int) for i in range(3)]
    h, s, v = [hsv[..., i].astype(int) for i in range(3)]
    K = lambda n: cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (n, n))
    navy = (v < 120) & (b > r + 8)                          # 紺の雲
    gold = (s > 90) & (h >= 8) & (h <= 36) & (v > 100)      # 金
    white = (v > 195) & (s < 70); white[:, :max(0, 125 - x0)] = False   # 白(左の 窓の 明るい所は 入れない)
    red = (s > 110) & ((h < 10) | (h > 165)) & (v > 80)     # 牌の「中」
    cand = ((navy | gold | white | red).astype(np.uint8)) * 255
    c = cv2.morphologyEx(cand, cv2.MORPH_CLOSE, K(25))
    o = cv2.morphologyEx(c, cv2.MORPH_OPEN, K(41))          # 細い線(梁・窓の枠)を とりのぞく
    n, lab, st, _ = cv2.connectedComponentsWithStats(o)
    big = 1 + int(np.argmax(st[1:, cv2.CC_STAT_AREA]))
    hull = (lab == big).astype(np.uint8) * 255
    hull[:, max(0, 692 - x0):] = 0                          # 右(ピンクの ぼやけた所)は 入れない
    hull[max(0, 322 - y0):, :] = 0                          # 下(庭の木の かげ)は 入れない
    ff = hull.copy(); m2 = np.zeros((hull.shape[0] + 2, hull.shape[1] + 2), np.uint8)
    cv2.floodFill(ff, m2, (0, 0), 255); hull = cv2.bitwise_or(hull, cv2.bitwise_not(ff))   # 文字・龍の 穴を うめる
    hull = cv2.dilate(hull, K(9))
    fg = ((gold | white | red).astype(np.uint8)) * 255
    fg = cv2.bitwise_and(fg, hull); fg = cv2.dilate(fg, K(5))                                # ロゴの 金・白・赤の部分
    base_roi = cv2.cvtColor(cv2.inpaint(cv2.cvtColor(roi, cv2.COLOR_RGB2BGR), fg, 7, cv2.INPAINT_TELEA), cv2.COLOR_BGR2RGB)
    soft_fg = cv2.GaussianBlur(fg.astype(np.float32) / 255, (0, 0), 2.0)[..., None]
    base = a.copy(); base[y0:y1, x0:x1] = (roi * (1 - soft_fg) + base_roi * soft_fg).astype(np.uint8)   # 土台: 雲だけ のこる
    Ms = cv2.GaussianBlur(hull.astype(np.float32) / 255, (0, 0), 5.0)
    Mf = np.zeros((H, W), np.float32); Mf[y0:y1, x0:x1] = Ms
    L = np.zeros((H, W, 3), np.float32); L[y0:y1, x0:x1] = roi.astype(np.float32) * Ms[..., None]
    Msh = np.zeros_like(Mf); Lsh = np.zeros_like(L)
    Msh[:, :W - dx] = Mf[:, dx:]; Lsh[:, :W - dx] = L[:, dx:]
    out = base.astype(np.float32) * (1 - Msh[..., None]) + Lsh
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8))

# ---------- ボタンの絵(スーパーサンプリングで 角を なめらかに) ----------
K = 8          # 内部の細かさ(画面1あたり 8画素)
OUTK = 2       # 出力の細かさ(画面1あたり 2画素)
def hexc(s, a=255):
    s = s.lstrip('#'); return (int(s[0:2], 16), int(s[2:4], 16), int(s[4:6], 16), a)
def vgrad(W, H, y0, y1, c0, c1):
    t = np.clip((np.arange(H) - y0) / max(1.0, (y1 - y0)), 0, 1)[:, None, None]
    c0 = np.array(c0, np.float32)[None, None, :]; c1 = np.array(c1, np.float32)[None, None, :]
    return np.broadcast_to(c0 * (1 - t) + c1 * t, (H, W, 4)).copy()
def rrmask(W, H, x, y, w, h, r):
    im = Image.new('L', (W, H), 0)
    ImageDraw.Draw(im).rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=r, fill=255)
    return np.array(im, np.float32) / 255.0
def over(dst, src_rgb, alpha):  # dst: float HxWx4 (非乗算の RGBA)  alpha: HxW(0..1)  src_rgb: HxWx(3|4)
    a = alpha[..., None]
    if src_rgb.shape[2] == 4: a = a * (src_rgb[..., 3:4] / 255.0)
    da = dst[..., 3:4] / 255.0
    oa = a + da * (1 - a)
    rgb = (src_rgb[..., :3] * a + dst[..., :3] * da * (1 - a)) / np.maximum(oa, 1e-6)
    dst[..., :3] = rgb; dst[..., 3:4] = oa * 255.0
def blur(a, s):
    return np.array(Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(s)), np.float32) / 255.0
def solid(W, H, c):
    out = np.zeros((H, W, 4), np.float32); out[..., 0], out[..., 1], out[..., 2], out[..., 3] = c[0], c[1], c[2], c[3]; return out
def finish(canvas, name):
    im = Image.fromarray(np.clip(canvas, 0, 255).astype(np.uint8), 'RGBA')
    W, H = im.size
    im = im.resize((W // K * OUTK, H // K * OUTK), Image.LANCZOS)
    im.save(os.path.join(OUT, name), quality=92, method=6, exact=True)
    return im.size

KINDS = {  # 外の枠(上, 下) / 中(上, 下) / 模様の色
    'play': dict(b0='#FFC22E', b1='#E8820A', f0='#FFE27A', f1='#FFB225', pat=None, sb0='#FFD23F', sb1='#F07A00', sf0='#FFEB84', sf1='#FFA214'),   # 「麻雀をはじめる」は 鮮やかな 黄色っぽい オレンジ
    'quiz': dict(b0='#8FB1CC', b1='#4C6C86', f0='#EEF4FA', f1='#CCDDEC', pat='#7FA3C4'),
    'study': dict(b0='#9CCB72', b1='#5E9140', f0='#F2F7E4', f1='#D2E6B6', pat='#8DBB66'),
    'set': dict(b0='#CDBBA0', b1='#A28E72', f0='#FAF4EA', f1='#E4D8C6', pat=None),
}
def make_card(kind, sel, w, h, r, name, M=18):
    k = KINDS[kind]
    W, H = int((w + 2 * M) * K), int((h + 2 * M) * K)
    c = np.zeros((H, W, 4), np.float32)
    x, y, ww, hh, rr = M * K, M * K, w * K, h * K, r * K
    outer = rrmask(W, H, x, y, ww, hh, rr)
    # かげ / 光(えらんでいる時は 金の光)
    if sel:
        glow = blur(rrmask(W, H, x - 3 * K, y - 3 * K, ww + 6 * K, hh + 6 * K, rr + 3 * K), 7 * K * 0.9)
        over(c, solid(W, H, hexc('#FFC837')), np.clip(glow * 1.6, 0, 1) * 0.85)
        ring = rrmask(W, H, x - 3 * K, y - 3 * K, ww + 6 * K, hh + 6 * K, rr + 3 * K)
        over(c, solid(W, H, hexc('#FFFFFF')), ring)                       # 白い外わく
    sh = blur(rrmask(W, H, x, y + 3 * K, ww, hh, rr), 3.2 * K)
    over(c, solid(W, H, hexc('#000000')), sh * (0.30 if not sel else 0.18) * (1 - (ring if sel else 0)))
    # 外の枠(上から下へ 色がかわる)
    bw = (4.2 if sel else 3.0)
    if sel: b0, b1 = hexc(k.get('sb0', '#FFE27A')), hexc(k.get('sb1', '#DC9A12'))
    else: b0, b1 = hexc(k['b0']), hexc(k['b1'])
    over(c, vgrad(W, H, y, y + hh, b0, b1), outer)
    # 中
    inner = rrmask(W, H, x + bw * K, y + bw * K, ww - 2 * bw * K, hh - 2 * bw * K, rr - bw * K)
    if sel: f0, f1 = hexc(k.get('sf0', '#FFF5BE')), hexc(k.get('sf1', '#FFD94F'))
    else: f0, f1 = hexc(k['f0']), hexc(k['f1'])
    over(c, vgrad(W, H, y, y + hh, f0, f1), inner)
    # 左(絵の所)を すこし 明るく(右へ すっと きえる)
    xs = np.arange(W, dtype=np.float32)[None, :]
    lg = np.clip(1 - (xs - x) / (130 * K), 0, 1) * 0.40
    over(c, solid(W, H, (255, 255, 255, 255)), inner * np.broadcast_to(lg, (H, W)))
    # 市松もよう(右の下のほう・うすく)
    if k['pat'] and not sel:
        yy, xx = np.mgrid[0:H, 0:W]
        s = 15 * K
        chk = (((xx // s) + (yy // s)) % 2 == 0).astype(np.float32)
        fade = np.clip((xs - (x + ww * 0.50)) / (ww * 0.40), 0, 1) * np.clip((yy - (y + hh * 0.30)) / (hh * 0.7), 0, 1)
        over(c, solid(W, H, hexc(k['pat'])), inner * chk * fade * 0.16)
    # 上のつや
    gl = np.clip(1 - (np.arange(H, dtype=np.float32)[:, None] - y) / (hh * 0.50), 0, 1) ** 1.6
    over(c, solid(W, H, (255, 255, 255, 255)), inner * np.broadcast_to(gl, (H, W)) * 0.45)
    # 内がわの 白い細い線(つやのふち)
    rim = rrmask(W, H, x + bw * K, y + bw * K, ww - 2 * bw * K, hh - 2 * bw * K, rr - bw * K) - rrmask(W, H, x + (bw + 1.2) * K, y + (bw + 1.2) * K, ww - 2 * (bw + 1.2) * K, hh - 2 * (bw + 1.2) * K, rr - (bw + 1.2) * K)
    over(c, solid(W, H, (255, 255, 255, 255)), np.clip(rim, 0, 1) * 0.55)
    return finish(c, name), M

def make_pill(sel, w, h, name, M=10):
    W, H = int((w + 2 * M) * K), int((h + 2 * M) * K)
    c = np.zeros((H, W, 4), np.float32)
    x, y, ww, hh = M * K, M * K, w * K, h * K
    rr = hh // 2
    if sel:
        glow = blur(rrmask(W, H, x - 2 * K, y - 2 * K, ww + 4 * K, hh + 4 * K, rr + 2 * K), 5 * K)
        over(c, solid(W, H, hexc('#FFC837')), np.clip(glow * 1.6, 0, 1) * 0.85)
        ring = rrmask(W, H, x - 2.4 * K, y - 2.4 * K, ww + 4.8 * K, hh + 4.8 * K, rr + 2.4 * K)
        over(c, solid(W, H, hexc('#FFFFFF')), ring)
    sh = blur(rrmask(W, H, x, y + 2 * K, ww, hh, rr), 2.4 * K)
    over(c, solid(W, H, hexc('#000000')), sh * 0.32 * (1 - (ring if sel else 0)))
    outer = rrmask(W, H, x, y, ww, hh, rr)
    bw = 3.0 if sel else 1.7
    b0, b1 = (hexc('#FFE08A'), hexc('#E0A92A')) if sel else (hexc('#D8B67A'), hexc('#7C6240'))
    over(c, vgrad(W, H, y, y + hh, b0, b1), outer)
    inner = rrmask(W, H, x + bw * K, y + bw * K, ww - 2 * bw * K, hh - 2 * bw * K, rr - bw * K)
    f0, f1 = (hexc('#5B4524', 245), hexc('#3D2D17', 245)) if sel else (hexc('#3F3128', 232), hexc('#241B15', 238))
    over(c, vgrad(W, H, y, y + hh, f0, f1), inner)
    gl = np.clip(1 - (np.arange(H, dtype=np.float32)[:, None] - y) / (hh * 0.55), 0, 1) ** 1.5
    over(c, solid(W, H, (255, 255, 255, 255)), inner * np.broadcast_to(gl, (H, W)) * 0.16)
    return finish(c, name), M

def make_panel(w, h, name):
    W, H = int(w * K), int(h * K)
    c = np.zeros((H, W, 4), np.float32)
    outer = rrmask(W, H, 0, 0, W, H, 8 * K)
    over(c, vgrad(W, H, 0, H, hexc('#0E1620', 168), hexc('#0A1018', 184)), outer)
    gold = hexc('#D9B66A', 235)
    d = ImageDraw.Draw(Image.new('RGBA', (1, 1)))
    lay = Image.new('RGBA', (W, H), (0, 0, 0, 0)); dr = ImageDraw.Draw(lay)
    ins = 6 * K; lw = int(1.1 * K)
    dr.rectangle([ins, ins, W - ins, H - ins], outline=gold, width=lw)           # 金のうす線の 枠
    for (cx, cy, sx, sy) in [(ins, ins, 1, 1), (W - ins, ins, -1, 1), (ins, H - ins, 1, -1), (W - ins, H - ins, -1, -1)]:
        L = 12 * K; t = int(2.2 * K)
        dr.line([(cx - sx * 3 * K, cy), (cx + sx * L, cy)], fill=hexc('#F0D58C'), width=t)      # 四すみの かざり
        dr.line([(cx, cy - sy * 3 * K), (cx, cy + sy * L)], fill=hexc('#F0D58C'), width=t)
    ty = 50 * K                                                                   # タイトルの下の線
    dr.line([(14 * K, ty), (W - 14 * K, ty)], fill=gold, width=lw)
    for xx in (14 * K, W - 14 * K): dr.ellipse([xx - 2.4 * K, ty - 2.4 * K, xx + 2.4 * K, ty + 2.4 * K], fill=hexc('#F0D58C'))
    a = np.array(lay, np.float32)
    over(c, a[..., :3], a[..., 3] / 255.0)
    return finish(c, name)

# ---------- アイコン(手本から 切りぬく) ----------
def icon(name, box, mode, out_w, rgb=(255, 255, 255)):
    x0, y0, x1, y1 = box
    cr = np.array(mock.crop(box).convert('L'), np.float32)
    if mode == 'light':   # 暗い地に 白い絵
        lo, hi = np.percentile(cr, 25), np.percentile(cr, 99.5)
        a = np.clip((cr - lo - 10) / max(1.0, hi - lo - 10), 0, 1)
    else:                 # 明るい地に 暗い絵
        lo, hi = np.percentile(cr, 0.5), np.percentile(cr, 75)
        a = np.clip((hi - cr - 12) / max(1.0, hi - lo - 12), 0, 1)
    # ごみ(まわりの 地の ムラ)を 取る: 大きな かたまりだけ のこす(アイコンは 1つの かたまり + ふち)
    bw = (a > 0.3).astype(np.uint8)
    n, lab, st, _ = cv2.connectedComponentsWithStats(bw, connectivity=8)
    if n > 1:
        big = max(st[1:, cv2.CC_STAT_AREA])
        keep = np.zeros_like(bw)
        for i in range(1, n):
            if st[i, cv2.CC_STAT_AREA] >= 0.10 * big: keep[lab == i] = 1
        keep = cv2.dilate(keep, np.ones((5, 5), np.uint8))
        a = a * keep
    h, w = a.shape
    rgba = np.zeros((h, w, 4), np.uint8)
    rgba[..., 0], rgba[..., 1], rgba[..., 2] = rgb
    rgba[..., 3] = (a * 255).astype(np.uint8)
    im = Image.fromarray(rgba, 'RGBA')
    bb = im.getchannel('A').point(lambda v: 255 if v > 40 else 0).getbbox()
    if bb: im = im.crop(bb)
    s = out_w * OUTK / im.size[0]   # 画面の大きさ(out_w)の 2倍の細かさ
    im = im.resize((out_w * OUTK, max(1, round(im.size[1] * s))), Image.LANCZOS)
    im.save(os.path.join(OUT, name), quality=95, method=6, exact=True)
    return (im.size[0] // OUTK, im.size[1] // OUTK)   # 画面での 大きさ

if __name__ == '__main__':
    if cv2 is None: sys.exit('opencv-python-headless が いります(pip install opencv-python-headless)')
    make_bg()
    # 右のボタン: 幅394 高さ76(設定は 幅332 高さ46)
    for kind, sel in [(k, s) for k in ('play', 'quiz', 'study') for s in (False, True)]:
        print(kind, sel, make_card(kind, sel, 394, 76, 26, 'card_%s_%s.webp' % (kind, 's' if sel else 'n')))
    for sel in (False, True):
        print('set', sel, make_card('set', sel, 332, 46, 16, 'card_set_%s.webp' % ('s' if sel else 'n')))
        for pw in (168, 152, 160):   # 左の丸ボタンの 幅(上の段: 168+152 / 下の段: 160+160)
            print('pill', pw, sel, make_pill(sel, pw, 36, 'pill%d_%s.webp' % (pw, 's' if sel else 'n')))
    print('panel', make_panel(324, 150, 'panel.webp'))
    print(icon('ic_bars.webp', (66, 722, 130, 784), 'light', 22))
    print(icon('ic_trophy.webp', (366, 722, 436, 784), 'light', 24))
    print(icon('ic_pad.webp', (64, 816, 136, 876), 'light', 28))
    print(icon('ic_info.webp', (372, 816, 432, 876), 'light', 22))
    print(icon('ic_flower.webp', (138, 470, 200, 532), 'light', 26, (240, 202, 112)))
    print(icon('ic_gear.webp', (990, 716, 1066, 788), 'dark', 26, (40, 34, 30)))
