/* シンプル操作 AI本格麻雀 — Raspberry Pi 用ネイティブ版(試作)
   C → SDL2 → Linux。ゲームの頭脳は JavaScript(QuickJS)のまま使い回す。
   使い方: ./mj <ゲームのフォルダ(mahjong)> [--shots 出力フォルダ] [--auto] [--frames N] */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <errno.h>
#include <ctype.h>
#include <execinfo.h>
#include <dlfcn.h>
#include <pthread.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>
#include <SDL_mixer.h>
#ifndef NO_VIDEO
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
#include <libavutil/opt.h>
#include <libavutil/channel_layout.h>
#endif
#include "quickjs.h"
#include "shanten.h"

static SDL_Texture *tgt = NULL; static SDL_Texture *lay[32];  /* 画面の絵のキャッシュ(0〜3は対局の卓、4〜19は 動かないページ用) */ static SDL_Rect curview = { 0, 0, 832, 468 };
static SDL_Window *win; static SDL_Renderer *ren; static JSContext *ctx; static JSRuntime *rt;
static int quit_dev = 0; /* Ctrl+Q で終えたとき 1(開発・更新用)。 このときは 終了コード 10 を返し、kiosk.sh が普通のコマンド画面に戻す */
static char root[1024] = "."; static int quitf = 0; static TTF_Font *fonts[200]; static int fsz[200]; static int nfonts = 0;
static char fontpath[1024];
#define W 832
#define H 468
static double nowms(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000.0+t.tv_nsec/1e6; }
static volatile double wd_beat = 0; static volatile int wd_on = 0; static const char *volatile wd_ph = "起動"; static char wd_last[120] = "-"; /* 止まったときの見はり用: 本体の1周が 回った時刻・いまの段階・さいごに読みこんだもの */
static void wd_note(const char *k, const char *p){ size_t l = p ? strlen(p) : 0; if (l > 34) { p += l - 34; while ((*p & 0xC0) == 0x80) p++; } snprintf(wd_last, sizeof wd_last, "%s %s", k, p ? p : ""); }

static void bgm_log(const char *what, double ms, const char *path); /* あとで定義(mjdata/stall.log に書く) */
static double nowms(void);
static char g_scene[96] = ""; /* いまの場面(東二局・結果 など)。 JS が知らせる。 記録の各行に そえる(調べるとき用) */
static int g_diag = 0; /* 調査用の記録(音の途切れ・メモリの待ち・曲を開く時間など)を取るか。 ふだんは 0(取らない)。 ~/mjdata/diag というファイルを作ると 1(次の起動から)。 MJ_LOG でも 1 */
/* ---- 画像・文字のキャッシュ ---- */
typedef struct { char key[200]; unsigned hs; SDL_Texture *tex; int w, h; } Ent;
static unsigned hashs(const char *s){ unsigned h = 2166136261u; while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; } return h; }
#define NIMG 2048 /* 絵のキャッシュの数。 前は760で、いっぱいになると 新しい絵が 黙って出なくなっていた(長く遊ぶと 画面の一部が出ない・止まって見える もとの疑い) */
static volatile int g_texfail = 0; /* 絵・文字・層の 作成に失敗した回数(メモリ不足など)。 JS が gfx.fails() で 見て、増えていたら 捨てられる絵を捨てて やりなおす */
#define NTXT 1200
static Ent imgs[NIMG]; static int nimg = 0; static Ent txts[NTXT]; static int ntxt = 0; static int txtnext = 0;
static void tex_fail(const char *what, const char *name){ g_texfail++; static double lt = 0; double nw = nowms(); if (nw - lt > 3000) { lt = nw; char nm[300]; snprintf(nm, sizeof nm, "%s %.120s (%.100s) 絵%d枚", what, name ? name : "", SDL_GetError(), nimg); bgm_log("tex-fail", 0, nm); } }
static SDL_Texture *getimg(const char *path, int *w, int *h){
  unsigned hp = hashs(path);
  for (int i = 0; i < nimg; i++) if (imgs[i].hs == hp && !strcmp(imgs[i].key, path)) { if (w) *w = imgs[i].w; if (h) *h = imgs[i].h; return imgs[i].tex; }
  if (nimg >= NIMG) return NULL;
  char full[1400]; if (path[0] == '/') snprintf(full, sizeof full, "%s", path); else snprintf(full, sizeof full, "%s/%s", root, path); /* 「/」から始まる名前は、そのままの場所(ビデオのサムネイル用) */
  if (!strncmp(path, "img/", 4)) { char alt[1400]; snprintf(alt, sizeof alt, "%s/native/img/%s", root, path + 4); FILE *tf = fopen(alt, "rb"); if (tf) { fclose(tf); strcpy(full, alt); } } /* 実機用に小さくした絵(native/img)が、あれば、そちらを使う */
  wd_note("絵", path); double tl0 = nowms(); SDL_Surface *s = IMG_Load(full); if (!s) { fprintf(stderr, "img? %s (%s)\n", full, IMG_GetError()); return NULL; } double tl1 = nowms();
  SDL_Texture *t = SDL_CreateTextureFromSurface(ren, s); if (!t) { tex_fail("絵", path); SDL_FreeSurface(s); return NULL; } /* 作れなかった絵は キャッシュに入れない(入れると、あとで メモリが空いても ずっと出ない) */ if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); /* 透明のない絵(水面など)も、薄く重ねられるように */ { double d = nowms() - tl0; if (d >= 80) { char nm[260]; snprintf(nm, sizeof nm, "展開=%.0fms 画面用=%.0fms %.150s", tl1 - tl0, nowms() - tl1, path); bgm_log("slow-img", d, nm); } } /* 初めて読む絵が、80ms以上かかったら記録 */
  Ent *e = &imgs[nimg++]; e->hs = hp; strncpy(e->key, path, 199); e->tex = t; e->w = s->w; e->h = s->h; SDL_FreeSurface(s);
  if (w) *w = e->w; if (h) *h = e->h; return t;
}
/* 絵の形(透明でないところ)だけを、黄色一色にぬった絵。ボタンのふちを光らせるのに使う */
static SDL_Texture *getsil(const char *path, int *w, int *h){
  char key[260]; snprintf(key, sizeof key, "%.240s#sil", path); unsigned hp = hashs(key);
  for (int i = 0; i < nimg; i++) if (imgs[i].hs == hp && !strcmp(imgs[i].key, key)) { if (w) *w = imgs[i].w; if (h) *h = imgs[i].h; return imgs[i].tex; }
  if (nimg >= NIMG) return NULL;
  char full[1400]; snprintf(full, sizeof full, "%s/%s", root, path);
  SDL_Surface *s0 = IMG_Load(full); if (!s0) return NULL;
  SDL_Surface *s = SDL_ConvertSurfaceFormat(s0, SDL_PIXELFORMAT_ARGB8888, 0); SDL_FreeSurface(s0); if (!s) return NULL;
  SDL_LockSurface(s); for (int y = 0; y < s->h; y++) { Uint32 *row = (Uint32 *)((Uint8 *)s->pixels + y * s->pitch); for (int x = 0; x < s->w; x++) { Uint32 a = row[x] >> 24; row[x] = (a << 24) | (255u << 16) | (222u << 8) | 70u; } } SDL_UnlockSurface(s);
  SDL_Texture *t = SDL_CreateTextureFromSurface(ren, s); if (!t) { tex_fail("ふち", path); SDL_FreeSurface(s); return NULL; }
  Ent *e = &imgs[nimg++]; e->hs = hp; strncpy(e->key, key, 199); e->tex = t; e->w = s->w; e->h = s->h; SDL_FreeSurface(s);
  if (w) *w = e->w; if (h) *h = e->h; return t;
}
static char datadir[1200];
static int font_rec = 0; /* 1のとき、はじめて開いた大きさを fonts.txt に書く(先読みが終わったあとだけ) */
static TTF_Font *getfont(int sz){ /* sz がマイナスのときは、太字(字の大きさ = -sz) */
  for (int i = 0; i < nfonts; i++) if (fsz[i] == sz) return fonts[i];
  if (nfonts >= 200) { int best = 0, bd = 1 << 30; for (int i = 0; i < nfonts; i++) { int d = abs(abs(fsz[i]) - abs(sz)) * 4 + ((fsz[i] < 0) != (sz < 0)); if (d < bd) { bd = d; best = i; } } return fonts[best]; } /* いっぱいのときは、いちばん近い大きさの字を使う(小さな字にならないように) */
  wd_note("字体", ""); double tl0 = nowms(); TTF_Font *f = TTF_OpenFont(fontpath, sz < 0 ? -sz : sz); if (f && sz < 0) TTF_SetFontStyle(f, TTF_STYLE_BOLD); if (!f) { fprintf(stderr, "font? %s\n", TTF_GetError()); return NULL; }
  { double d = nowms() - tl0; if (d >= 80) { char nm[40]; snprintf(nm, sizeof nm, "size=%d", sz); bgm_log("slow-font", d, nm); } } /* 初めての大きさの字が、80ms以上かかったら記録 */
  fonts[nfonts] = f; fsz[nfonts++] = sz;
  if (font_rec) { char fp[1400]; snprintf(fp, sizeof fp, "%s/fonts.txt", datadir); FILE *ff = fopen(fp, "a"); if (ff) { fprintf(ff, "%d\n", sz); fclose(ff); } } /* 使った大きさを覚えておく(次の起動で、先に開く) */
  return f;
}
static volatile int g_dry = 0; /* 1のあいだは、絵を描かずに、文字の下ごしらえ(キャッシュ)だけする */
static SDL_Texture *gettext(const char *s, int sz, int r, int g, int b, int *w, int *h){
  char key[200]; snprintf(key, sizeof key, "%d|%d,%d,%d|%.150s", sz, r, g, b, s);
  unsigned hk = hashs(key);
  for (int i = 0; i < ntxt; i++) if (txts[i].hs == hk && !strcmp(txts[i].key, key)) { *w = txts[i].w; *h = txts[i].h; return txts[i].tex; }
  TTF_Font *f = getfont(sz); if (!f) return NULL;
  wd_note("文字", s); double tl0 = nowms(); SDL_Color c = { r, g, b, 255 }; SDL_Surface *su = TTF_RenderUTF8_Blended(f, s, c); if (!su) return NULL; double tl1 = nowms();
  SDL_Texture *t = SDL_CreateTextureFromSurface(ren, su); if (!t) { tex_fail("文字", s); SDL_FreeSurface(su); return NULL; } { double d = nowms() - tl0; if (d >= 60) { char nm[260]; snprintf(nm, sizeof nm, "raster=%.0fms 画面用=%.0fms %d:%.80s", tl1 - tl0, nowms() - tl1, sz, s); bgm_log("slow-text", d, nm); } } /* 初めての文字が、60ms以上かかったら記録 */
  Ent *e; if (ntxt < NTXT) e = &txts[ntxt++]; else { e = &txts[txtnext]; txtnext = (txtnext + 1) % NTXT; if (e->tex) SDL_DestroyTexture(e->tex); } /* いっぱいになったら、古いものから1つずつ入れ替える(全部捨てて作り直すと、一瞬止まる) */
  e->hs = hk; strncpy(e->key, key, 199); e->tex = t; e->w = su->w; e->h = su->h; SDL_FreeSurface(su);
  *w = e->w; *h = e->h; return t;
}


/* ---- JS に渡す描画の道具 ---- */
static int ai(JSContext *c, JSValueConst v){ int32_t x = 0; JS_ToInt32(c, &x, v); return x; }
static JSValue j_dry(JSContext *c, JSValueConst t, int n, JSValueConst *a){ g_dry = n > 0 ? ai(c,a[0]) : 0; return JS_UNDEFINED; }
static JSValue j_rrect(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* 角の丸い四角を、1回の呼び出しで(JSの rrect と同じ形・なめらかな縁) */
  if (g_dry) return JS_UNDEFINED;
  int x = ai(c,a[0]), y = ai(c,a[1]), w = ai(c,a[2]), h = ai(c,a[3]), r = ai(c,a[4]), cr = ai(c,a[5]), cg = ai(c,a[6]), cb = ai(c,a[7]), al = n > 8 ? ai(c,a[8]) : 255;
  if (r > h / 2) r = h / 2; if (r > w / 2) r = w / 2; if (r < 0) r = 0;
  SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
  for (int dy = 0; dy < r; dy++) {
    double d = r - dy - 0.5, q = (double)r * r - d * d; if (q < 0) q = 0; double xo = r - sqrt(q); int xi = (int)ceil(xo - 1e-6); double cov = xi - xo;
    SDL_SetRenderDrawColor(ren, cr, cg, cb, al);
    SDL_Rect r1 = { x + xi, y + dy, w - 2 * xi, 1 }, r2 = { x + xi, y + h - 1 - dy, w - 2 * xi, 1 }; SDL_RenderFillRect(ren, &r1); SDL_RenderFillRect(ren, &r2);
    if (cov > 0.04 && xi >= 1) { int aa = (int)floor(al * cov + 0.5); SDL_SetRenderDrawColor(ren, cr, cg, cb, aa);
      SDL_Rect p1 = { x + xi - 1, y + dy, 1, 1 }, p2 = { x + w - xi, y + dy, 1, 1 }, p3 = { x + xi - 1, y + h - 1 - dy, 1, 1 }, p4 = { x + w - xi, y + h - 1 - dy, 1, 1 };
      SDL_RenderFillRect(ren, &p1); SDL_RenderFillRect(ren, &p2); SDL_RenderFillRect(ren, &p3); SDL_RenderFillRect(ren, &p4); }
  }
  SDL_SetRenderDrawColor(ren, cr, cg, cb, al); SDL_Rect m = { x, y + r, w, h - 2 * r }; SDL_RenderFillRect(ren, &m); return JS_UNDEFINED; }
static JSValue j_fill(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (g_dry) return JS_UNDEFINED; SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND); SDL_SetRenderDrawColor(ren, ai(c,a[4]), ai(c,a[5]), ai(c,a[6]), n > 7 ? ai(c,a[7]) : 255); SDL_Rect r = { ai(c,a[0]), ai(c,a[1]), ai(c,a[2]), ai(c,a[3]) }; SDL_RenderFillRect(ren, &r); return JS_UNDEFINED; }
static JSValue j_frame(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (g_dry) return JS_UNDEFINED; SDL_SetRenderDrawColor(ren, ai(c,a[4]), ai(c,a[5]), ai(c,a[6]), 255); int th = n > 7 ? ai(c,a[7]) : 1; for (int i = 0; i < th; i++) { SDL_Rect r = { ai(c,a[0])+i, ai(c,a[1])+i, ai(c,a[2])-2*i, ai(c,a[3])-2*i }; SDL_RenderDrawRect(ren, &r); } return JS_UNDEFINED; }
static JSValue j_image(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (g_dry) return JS_UNDEFINED;
  const char *p = JS_ToCString(c, a[0]); int w, h; SDL_Texture *tx = getimg(p, &w, &h); JS_FreeCString(c, p); if (!tx) return JS_FALSE;
  SDL_Rect d = { ai(c,a[1]), ai(c,a[2]), ai(c,a[3]), ai(c,a[4]) }; SDL_SetTextureAlphaMod(tx, n > 5 ? ai(c,a[5]) : 255); SDL_RenderCopy(ren, tx, NULL, &d); return JS_TRUE; }
static JSValue j_imagesil(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (g_dry) return JS_UNDEFINED;
  const char *p = JS_ToCString(c, a[0]); int w, h; SDL_Texture *tx = getsil(p, &w, &h); JS_FreeCString(c, p); if (!tx) return JS_FALSE;
  SDL_Rect d = { ai(c,a[1]), ai(c,a[2]), ai(c,a[3]), ai(c,a[4]) }; SDL_SetTextureAlphaMod(tx, n > 5 ? ai(c,a[5]) : 255); SDL_RenderCopy(ren, tx, NULL, &d); return JS_TRUE; }
typedef struct { int kind; SDL_Texture *tx; SDL_Rect d, sr; Uint8 r, g, b, a; double ang; } TopImg; static TopImg topq[160]; static int ntop = 0; /* kind: 0=絵 1=四角 2=文字(順番どおりに、最後に描く) */ /* 画面に出す直前に、窓の本当の解像度で描く絵(顔など。くっきり見せるため) */
static JSValue j_imagetop(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (g_dry) return JS_UNDEFINED;
  const char *p = JS_ToCString(c, a[0]); int w, h; SDL_Texture *tx = getimg(p, &w, &h); JS_FreeCString(c, p); if (!tx) return JS_FALSE; if (ntop >= 160) return JS_TRUE;
  TopImg *q = &topq[ntop++]; q->kind = 0; q->a = 255; q->ang = 0; q->tx = tx; q->d.x = ai(c,a[1]) + curview.x; q->d.y = ai(c,a[2]) + curview.y; q->d.w = ai(c,a[3]); q->d.h = ai(c,a[4]);
  q->sr.x = 0; q->sr.y = 0; q->sr.w = w; q->sr.h = h; /* 縦横の比が合わないときは、ゆがめず、上をそろえて切り取る */
  if (q->d.w * h > q->d.h * w) q->sr.h = h * 0 + (int)((double)w * q->d.h / q->d.w); else if (q->d.w * h < q->d.h * w) { q->sr.w = (int)((double)h * q->d.w / q->d.h); q->sr.x = (w - q->sr.w) / 2; }
  SDL_Rect z = { 0, 0, 0, 0 }; (void)z; return JS_TRUE; }
static JSValue j_imagerottop(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (g_dry) return JS_UNDEFINED; /* 絵(顔)より上に、回して・半透明で重ねる絵: (中心x, 中心y, 幅, 高さ, 不透明度0..255, 角度(度)) */
  const char *p = JS_ToCString(c, a[0]); int w, h; SDL_Texture *tx = getimg(p, &w, &h); JS_FreeCString(c, p); if (!tx) return JS_FALSE; if (ntop >= 160) return JS_TRUE;
  double cx, cy, ang; JS_ToFloat64(c, &cx, a[1]); JS_ToFloat64(c, &cy, a[2]); JS_ToFloat64(c, &ang, a[6]); int dw = ai(c,a[3]), dh = ai(c,a[4]);
  SDL_SetTextureScaleMode(tx, SDL_ScaleModeLinear); /* 回すと ギザギザにならないように */
  TopImg *q = &topq[ntop++]; q->kind = 0; q->tx = tx; q->a = (Uint8)ai(c,a[5]); q->ang = ang; q->d.w = dw; q->d.h = dh; q->d.x = (int)(cx - dw / 2.0) + curview.x; q->d.y = (int)(cy - dh / 2.0) + curview.y; q->sr.x = 0; q->sr.y = 0; q->sr.w = w; q->sr.h = h; return JS_TRUE; }
static JSValue j_filltop(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (g_dry) return JS_UNDEFINED; /* 絵(顔)より上に重ねる四角 */
  if (ntop >= 160) return JS_UNDEFINED; TopImg *q = &topq[ntop++]; q->kind = 1; q->tx = NULL; q->d.x = ai(c,a[0]) + curview.x; q->d.y = ai(c,a[1]) + curview.y; q->d.w = ai(c,a[2]); q->d.h = ai(c,a[3]); q->r = ai(c,a[4]); q->g = ai(c,a[5]); q->b = ai(c,a[6]); q->a = n > 7 ? ai(c,a[7]) : 255; return JS_UNDEFINED; }
static JSValue j_texttop(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (g_dry) return JS_UNDEFINED; /* 絵(顔)より上に重ねる文字 */
  const char *s = JS_ToCString(c, a[0]); int w = 0, h = 0, al = n > 7 ? ai(c,a[7]) : 0; SDL_Texture *tx = (s && *s) ? gettext(s, ai(c,a[3]), ai(c,a[4]), ai(c,a[5]), ai(c,a[6]), &w, &h) : NULL; JS_FreeCString(c, s);
  if (!tx || ntop >= 160) return JS_NewInt32(c, 0);
  int x = ai(c,a[1]); if (al == 1) x -= w / 2; else if (al == 2) x -= w;
  TTF_Font *ft = getfont(ai(c,a[3])); int dyn = ft ? (int)(abs(ai(c,a[3])) * 0.86) - TTF_FontAscent(ft) : 0;
  TopImg *q = &topq[ntop++]; q->kind = 2; q->tx = tx; q->d.x = x + curview.x; q->d.y = ai(c,a[2]) + dyn + curview.y; q->d.w = w; q->d.h = h; q->sr.x = 0; q->sr.y = 0; q->sr.w = w; q->sr.h = h; return JS_NewInt32(c, w); }
static JSValue j_text(JSContext *c, JSValueConst t, int n, JSValueConst *a){
  const char *s = JS_ToCString(c, a[0]); int w = 0, h = 0; int al = n > 7 ? ai(c,a[7]) : 0;
  SDL_Texture *tx = (s && *s) ? gettext(s, ai(c,a[3]), ai(c,a[4]), ai(c,a[5]), ai(c,a[6]), &w, &h) : NULL; JS_FreeCString(c, s);
  if (!tx) return JS_NewInt32(c, 0);
  if (g_dry) return JS_NewInt32(c, w);
  int x = ai(c,a[1]); if (al == 1) x -= w / 2; else if (al == 2) x -= w;
  TTF_Font *ft = getfont(ai(c,a[3])); int dyn = ft ? (int)(abs(ai(c,a[3])) * 0.86) - TTF_FontAscent(ft) : 0; /* 漢字の字面の上端を y に合わせる(フォントごとの行の高さの違いで、下に寄らないように) */
  SDL_Rect d = { x, ai(c,a[2]) + dyn, w, h }; SDL_SetTextureAlphaMod(tx, 255); SDL_RenderCopy(ren, tx, NULL, &d); return JS_NewInt32(c, w); }
static JSValue j_imagerot(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (g_dry) return JS_UNDEFINED; /* 回して描く: (x,y)は、回したあとの外枠の左上。w,hは、回す前の大きさ */
  const char *p = JS_ToCString(c, a[0]); int w, h; SDL_Texture *tx = getimg(p, &w, &h); JS_FreeCString(c, p); if (!tx) return JS_FALSE;
  int x = ai(c,a[1]), y = ai(c,a[2]), dw = ai(c,a[3]), dh = ai(c,a[4]), ang = ai(c,a[6]); int bw = (ang == 90 || ang == 270) ? dh : dw, bh = (ang == 90 || ang == 270) ? dw : dh;
  SDL_Rect d = { x + bw / 2 - dw / 2, y + bh / 2 - dh / 2, dw, dh }; SDL_SetTextureAlphaMod(tx, ai(c,a[5])); SDL_RenderCopyEx(ren, tx, NULL, &d, (double)ang, NULL, SDL_FLIP_NONE); return JS_TRUE; }
static JSValue j_textrot(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (g_dry) return JS_UNDEFINED; /* 回した文字: (cx,cy)を中心に */
  const char *s = JS_ToCString(c, a[0]); int w = 0, h = 0; SDL_Texture *tx = (s && *s) ? gettext(s, ai(c,a[3]), ai(c,a[4]), ai(c,a[5]), ai(c,a[6]), &w, &h) : NULL; JS_FreeCString(c, s);
  if (!tx) return JS_NewInt32(c, 0);
  TTF_Font *ft2 = getfont(ai(c,a[3])); int sz2 = ai(c,a[3]), off2 = ft2 ? (TTF_FontAscent(ft2) - (int)(sz2 * 0.38)) - h / 2 : 0; /* 字面の中心を、中心に合わせる */
  SDL_Rect d = { ai(c,a[1]) - w / 2, ai(c,a[2]) - h / 2, w, h }; SDL_SetTextureAlphaMod(tx, 255); SDL_RenderCopyEx(ren, tx, NULL, &d, (double)ai(c,a[7]), NULL, SDL_FLIP_NONE); return JS_NewInt32(c, w); }
static JSValue j_measure(JSContext *c, JSValueConst t, int n, JSValueConst *a){ const char *s = JS_ToCString(c, a[0]); int w = 0, h = 0; TTF_Font *f = getfont(ai(c,a[1])); if (f && s) TTF_SizeUTF8(f, s, &w, &h); JS_FreeCString(c, s); return JS_NewInt32(c, w); }
static JSValue j_clip(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (n < 4) { SDL_RenderSetClipRect(ren, NULL); return JS_UNDEFINED; } SDL_Rect r = { ai(c,a[0]), ai(c,a[1]), ai(c,a[2]), ai(c,a[3]) }; SDL_RenderSetClipRect(ren, &r); return JS_UNDEFINED; }
static JSValue j_view(JSContext *c, JSValueConst t, int n, JSValueConst *a){ SDL_Rect r = { ai(c,a[0]), ai(c,a[1]), W - ai(c,a[0]), H - ai(c,a[1]) }; curview = r; SDL_RenderSetViewport(ren, &r); return JS_UNDEFINED; }
/* 描いた絵を、1枚の絵(層)にためておき、あとは貼るだけにする(動かない部分の描き直しを省く) */
static SDL_Texture *lay_prev = NULL; static int lay_in = 0; /* 面に描く前の描き先(終わったら、そこへ戻す) */
static JSValue j_layerbegin(JSContext *c, JSValueConst t, int n, JSValueConst *a){ int i = ai(c,a[0]); if (i < 0 || i >= 32) return JS_UNDEFINED; if (!lay[i]) { lay[i] = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, W, H); if (!lay[i]) { tex_fail("層", ""); return JS_FALSE; } /* 層が作れなかった: 描き先は そのまま(画面の絵)。 JS は false を見て、層に入れずに 直接 描く */ SDL_SetTextureBlendMode(lay[i], SDL_BLENDMODE_BLEND); } if (!lay_in) lay_prev = SDL_GetRenderTarget(ren); lay_in = 1; SDL_SetRenderTarget(ren, lay[i]); SDL_RenderSetViewport(ren, NULL); SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE); SDL_SetRenderDrawColor(ren, 0, 0, 0, 0); SDL_RenderClear(ren); SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND); return JS_TRUE; }
static JSValue j_layerend(JSContext *c, JSValueConst t, int n, JSValueConst *a){ SDL_SetRenderTarget(ren, lay_in ? lay_prev : tgt); lay_in = 0; SDL_RenderSetViewport(ren, &curview); return JS_UNDEFINED; }
static JSValue j_grab(JSContext *c, JSValueConst t, int n, JSValueConst *a){ int i = ai(c,a[0]); if (i < 0 || i >= 32 || lay_in) return JS_UNDEFINED; if (!lay[i]) { lay[i] = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, W, H); if (!lay[i]) { tex_fail("層(写し)", ""); return JS_UNDEFINED; } SDL_SetTextureBlendMode(lay[i], SDL_BLENDMODE_BLEND); } SDL_SetRenderTarget(ren, lay[i]); SDL_RenderSetViewport(ren, NULL); SDL_SetTextureBlendMode(tgt, SDL_BLENDMODE_NONE); SDL_RenderCopy(ren, tgt, NULL, NULL); SDL_SetTextureBlendMode(tgt, SDL_BLENDMODE_BLEND); SDL_SetRenderTarget(ren, tgt); SDL_RenderSetViewport(ren, &curview); return JS_UNDEFINED; } /* いま描いた画面を、そのまま 絵のキャッシュに写しておく(動かない背景に、動くものを重ねる演出を軽くするため) */
static volatile int g_status_js = 0; /* JS が 状態を 書きはじめたら 1(それまでは C の 起動中スレッドが 書きつづける) */
static JSValue j_status(JSContext *c, JSValueConst t, int n, JSValueConst *a){ g_status_js = 1; /* OLED表示用の状態を、ファイルに書く(同じ内容なら書かない。 書くときは、別名に書いて置きかえ) */
  static char last[1024]; const char *s = n > 0 ? JS_ToCString(c, a[0]) : NULL; if (!s) return JS_UNDEFINED;
  if (strncmp(s, last, sizeof last - 1) != 0) { const char *fp = getenv("MJ_OLED_FILE") ? getenv("MJ_OLED_FILE") : "/dev/shm/mj_oled.txt"; char tmp[300]; snprintf(tmp, sizeof tmp, "%s.tmp", fp);
    FILE *f = fopen(tmp, "w"); if (f) { fputs(s, f); fclose(f); rename(tmp, fp); snprintf(last, sizeof last, "%s", s); } }
  JS_FreeCString(c, s); return JS_UNDEFINED; }
static JSValue j_preload(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* 絵を、先に読み込んでおく(はじめて出すときに、画面が止まらないように) */
  const char *p = n > 0 ? JS_ToCString(c, a[0]) : NULL; if (!p) return JS_FALSE; int w, h; SDL_Texture *tx = getimg(p, &w, &h); JS_FreeCString(c, p); return tx ? JS_TRUE : JS_FALSE; }
static int listdir(const char *sub, const char *ext, char **out, int max, int n);
static JSValue j_unload(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* 名前が prefix で はじまる絵を、メモリから捨てる(使い終わった大きな絵。 描いている最中ではないときに) */
  const char *p = n > 0 ? JS_ToCString(c, a[0]) : NULL; if (!p) return JS_NewInt32(c, 0); size_t L = strlen(p); int cnt = 0; double ms = 0;
  for (int i = 0; i < nimg;) { if (!strncmp(imgs[i].key, p, L)) { ms += (double)imgs[i].w * imgs[i].h * 4; if (imgs[i].tex) SDL_DestroyTexture(imgs[i].tex); imgs[i] = imgs[nimg - 1]; memset(&imgs[nimg - 1], 0, sizeof(Ent)); nimg--; cnt++; } else i++; }
  if (cnt) { char nm[260]; snprintf(nm, sizeof nm, "%.150s を捨てた(%d枚 %.1fMB)", p, cnt, ms / 1048576); bgm_log("unload", 0, nm); }
  JS_FreeCString(c, p); return JS_NewInt32(c, cnt); }
static JSValue j_ls(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* フォルダの中の ファイル名(img/map/xx.webp のような形)の一覧 */
  const char *d = n > 0 ? JS_ToCString(c, a[0]) : NULL; const char *e = n > 1 ? JS_ToCString(c, a[1]) : NULL; JSValue arr = JS_NewArray(c); if (!d) { if (e) JS_FreeCString(c, e); return arr; }
  static char *lst[400]; int m = listdir(d, e ? e : ".webp", lst, 400, 0); for (int i = 0; i < m; i++) { JS_SetPropertyUint32(c, arr, i, JS_NewString(c, lst[i])); free(lst[i]); }
  JS_FreeCString(c, d); if (e) JS_FreeCString(c, e); return arr; }
static JSValue j_warm(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* ファイルを 前もって 読んでおく(SDカードの読みを 起動のうちに 済ませる。 絵や曲としては 開かない = メモリを使わない)。 第2引数: 読む最大バイト数(0=ぜんぶ) */
  static int nowarm = -1; if (nowarm < 0) { char nf[1500]; snprintf(nf, sizeof nf, "%s/nowarm", datadir); nowarm = access(nf, F_OK) == 0; } if (nowarm) return JS_NewInt32(c, 0); /* mjdata/nowarm があるときは 先読みをしない(前に 先読みで止まったとき、自動で作る。 消すと また先読みする) */
  const char *p = n > 0 ? JS_ToCString(c, a[0]) : NULL; if (!p) return JS_NewInt32(c, 0); long lim = n > 1 ? (long)ai(c, a[1]) : 0; char full[1400]; snprintf(full, sizeof full, "%s/%s", root, p); JS_FreeCString(c, p);
  int fd = open(full, O_RDONLY); if (fd < 0) return JS_NewInt32(c, 0); static char buf[65536]; long tot = 0; for (;;) { long want = sizeof buf; if (lim > 0 && lim - tot < want) want = lim - tot; if (want <= 0) break; ssize_t r = read(fd, buf, (size_t)want); if (r <= 0) break; tot += r; } close(fd); return JS_NewInt32(c, (int)(tot / 1024)); }
static JSValue j_layer(JSContext *c, JSValueConst t, int n, JSValueConst *a){ int i = ai(c,a[0]); if (i < 0 || i >= 32 || !lay[i]) return JS_UNDEFINED; SDL_Rect d = { 0, 0, W, H }; SDL_RenderCopy(ren, lay[i], NULL, &d); return JS_UNDEFINED; } /* 描く原点を動かす(画面の外側は切れる) */
static JSValue j_clear(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (g_dry) return JS_UNDEFINED; SDL_SetRenderDrawColor(ren, ai(c,a[0]), ai(c,a[1]), ai(c,a[2]), 255); SDL_RenderClear(ren); return JS_UNDEFINED; }
static double key_t0 = 0, kl_sum = 0, kl_max = 0; static int kl_n = 0; /* 入力→画面の遅れ: ボタンが押された時刻から、画面に出るまで(遅れの診断に出す) */
static JSValue j_keylat(JSContext *c, JSValueConst t, int n, JSValueConst *a){ JSValue arr = JS_NewArray(c); JS_SetPropertyUint32(c, arr, 0, JS_NewFloat64(c, kl_n ? kl_sum / kl_n : 0)); JS_SetPropertyUint32(c, arr, 1, JS_NewFloat64(c, kl_max)); JS_SetPropertyUint32(c, arr, 2, JS_NewInt32(c, kl_n)); kl_sum = kl_max = 0; kl_n = 0; return arr; } /* [平均ms, 最大ms, 回数] を返して、数えなおす */
static JSValue j_present(JSContext *c, JSValueConst t, int n, JSValueConst *a){ SDL_RenderPresent(ren); return JS_UNDEFINED; }
static char snappath[1600]; /* 試験用: gfx.snap(パス) で、次に画面に出す絵(顔・文字も入った完成形)を保存する */
static JSValue j_snap(JSContext *c, JSValueConst t, int n, JSValueConst *a){ const char *p = JS_ToCString(c, a[0]); if (p) { snprintf(snappath, sizeof snappath, "%s", p); JS_FreeCString(c, p); } return JS_UNDEFINED; }
static JSValue j_shot(JSContext *c, JSValueConst t, int n, JSValueConst *a){
  const char *p = JS_ToCString(c, a[0]); int ow, oh; SDL_GetRendererOutputSize(ren, &ow, &oh); SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, ow, oh, 32, SDL_PIXELFORMAT_ARGB8888);
  SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch); SDL_SaveBMP(s, p); SDL_FreeSurface(s); JS_FreeCString(c, p); return JS_UNDEFINED; }
static JSValue j_print(JSContext *c, JSValueConst t, int n, JSValueConst *a){ for (int i = 0; i < n; i++) { const char *s = JS_ToCString(c, a[i]); if (s) { printf("%s%s", i ? " " : "", s); JS_FreeCString(c, s); } } printf("\n"); fflush(stdout); return JS_UNDEFINED; }
/* Math.random の入れかえ: もとのは 起動した時の時計だけで 牌の並びが決まる。 ネットなしだと 時計は 毎回 同じ時刻から始まるので、OSの乱数(/dev/urandom)を元にする */
static uint64_t rnd_s = 0;
static void rnd_seed(void){ FILE *f = fopen("/dev/urandom", "rb"); if (f) { if (fread(&rnd_s, sizeof rnd_s, 1, f) != 1) rnd_s = 0; fclose(f); } if (!rnd_s) rnd_s = (uint64_t)(nowms() * 1e6) ^ ((uint64_t)getpid() << 40) ^ 0x9E3779B97F4A7C15ull; }
static JSValue j_random(JSContext *c, JSValueConst t, int n, JSValueConst *a){ rnd_s ^= rnd_s >> 12; rnd_s ^= rnd_s << 25; rnd_s ^= rnd_s >> 27; return JS_NewFloat64(c, (double)((rnd_s * 0x2545F4914F6CDD1Dull) >> 11) / 9007199254740992.0); }
static JSValue j_now(JSContext *c, JSValueConst t, int n, JSValueConst *a){ return JS_NewFloat64(c, nowms()); }
static JSValue j_quit(JSContext *c, JSValueConst t, int n, JSValueConst *a){ quitf = 1; return JS_UNDEFINED; }
/* 保存(成績など): <root>/save.json を読み書き */
static char datadir[1200]; /* セーブの置き場(下で決める) */
static int save_in_data = 0; /* 環境変数 MJ_DATA があるとき(読みとり専用のOSで使うとき)は、save.json も その置き場に書く */
static void savejson_path(char *p, size_t n){ if (save_in_data) snprintf(p, n, "%s/save.json", datadir); else snprintf(p, n, "%s/save.json", root); }
static JSValue j_load(JSContext *c, JSValueConst t, int n, JSValueConst *a){ char p[1520]; savejson_path(p, 1500); if (n > 0) strcat(p, ai(c, a[0]) == 1 ? ".tmp" : ".bak"); /* 引数あり = save.json が 無い・壊れているとき用。 1: 書きおわって 名前を付けかえる前のもの(いちばん新しい) 2: 1つ前の控え */ FILE *f = fopen(p, "rb"); if (!f) return JS_NULL; fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET); char *b = malloc(L + 1); fread(b, 1, L, f); b[L] = 0; fclose(f); JSValue v = JS_NewString(c, b); free(b); return v; }
static JSValue j_save(JSContext *c, JSValueConst t, int n, JSValueConst *a); /* 後で定義(別スレッドで書く) */


/* ---- 音(SDL_mixer): 効果音・声は短い音をキャッシュ、BGMはストリーム ---- */
typedef struct { char key[200]; Mix_Chunk *ch; double len; } Snd;
#define NSND 1200
static Snd snds[NSND]; static int nsnd = 0; static Mix_Music *bgm = NULL; static int audio_ok = 0; static double mvol = 1.0; static volatile int g_vvol = 128; static volatile float g_vtgt = 1.0f, g_vcur = 1.0f, g_vstep = 0.0f; /* BGMの音量: 目標と今の値(なめらかに変える。クリックノイズを出さない) */ /* 動画の音量(0〜128)。Mix_HookMusic の音には Mix_VolumeMusic が効かないので、自分でかける */
static Snd *getsnd(const char *path){
  char full[1400]; snprintf(full, sizeof full, "%s/%s", root, path);
  for (int i = 0; i < nsnd; i++) if (!strcmp(snds[i].key, path)) { if (!snds[i].ch && snds[i].len > 0) { wd_note("音", path); snds[i].ch = Mix_LoadWAV(full); } return snds[i].ch ? &snds[i] : NULL; } /* 一度 捨てた音(snd.drop)は、また使うときに 読みなおす */
  if (nsnd >= NSND) return NULL;
  Snd *e = &snds[nsnd++]; strncpy(e->key, path, 199); wd_note("音", path); e->ch = Mix_LoadWAV(full); e->len = 0;
  if (!e->ch) { fprintf(stderr, "snd? %s (%s)\n", full, Mix_GetError()); return NULL; }
  int fr, ch; Uint16 fm; Mix_QuerySpec(&fr, &fm, &ch); int bps = (fm & 0xFF) / 8; e->len = (double)e->ch->alen / (fr * ch * bps);
  return e;
}
/* 無音がつづくと、HDMIのテレビ・アンプが音の出口を眠らせて、つぎの音の出だしが切れる(最初の声の「トン」が欠ける)。 聞こえない大きさの雑音(±2/32768)を、いつも足して、眠らせない */
static unsigned dither_s = 12345u;
static void postmix_dither(void *u, Uint8 *stream, int len){ Sint16 *p = (Sint16 *)stream; int n = len / 2; unsigned s = dither_s; for (int i = 0; i < n; i++) { s = s * 1664525u + 1013904223u; int v = p[i] + (int)((s >> 29) & 3) - 1; if (v > 32767) v = 32767; if (v < -32768) v = -32768; p[i] = (Sint16)v; } dither_s = s; }
static volatile double au_last = 0, au_gap_max = 0; /* 音を出す側が 呼ばれた間隔の最大(ms)。 長いときは 音が途切れている */
static volatile unsigned au_beat = 0; static int au_dither = 0; /* 音を出す側(別スレッド)が動いているしるし。 止まったら、音の出口が壊れたと みなす */
static volatile int au_test_dead = 0; /* 試験用 */
static void postmix_cb(void *u, Uint8 *stream, int len){ { double nn = nowms(); if (au_last > 0 && nn - au_last > au_gap_max) au_gap_max = nn - au_last; au_last = nn; } if (!au_test_dead) au_beat++; if (au_dither) postmix_dither(u, stream, len); }
static void bgms_hook(void *u, Uint8 *st, int len); static int bgms_active(void); /* video.h にある */
static int audio_open_dev(void){
  int frq = getenv("MJ_AFREQ") ? atoi(getenv("MJ_AFREQ")) : 44100; /* 48000 に変える(MJ_AFREQ=48000)と、音が止まる不具合が出たので、ふだんは 44100 にもどした */
  if (Mix_OpenAudio(frq, MIX_DEFAULT_FORMAT, 2, getenv("MJ_ABUF") ? atoi(getenv("MJ_ABUF")) : 4096) != 0) return 0;
  Mix_AllocateChannels(16); int fr, nc; Uint16 fm; Mix_QuerySpec(&fr, &fm, &nc); au_dither = (fm == AUDIO_S16SYS && !getenv("MJ_NODITHER")); Mix_SetPostMix(postmix_cb, NULL); return 1; }
static volatile unsigned at_gen; /* 声の予約の世代(下で使う) */
static void bgm_log(const char *what, double ms, const char *path); /* あとで定義(mjdata/stall.log に書く) */
static int au_reopens = 0; static double au_last_try = 0, au_seen_t = 0; static unsigned au_seen = 0;
/* ---- メモリの見はり: ゲーム本体の大きさ・本体全体の空き・これまでの最小の空き。 30秒ごとに stall.log へ(何が多いかの内訳つき) ---- */
static double mem_rss = 0, mem_avail = 0, mem_minav = 1e9, mem_swap = 0, mem_cma = -1, mem_t = 0, mem_logt = 0;
static void mem_read(void){
  FILE *f = fopen("/proc/self/status", "r"); if (f) { char ln[200]; while (fgets(ln, sizeof ln, f)) { long kb; if (sscanf(ln, "VmRSS: %ld kB", &kb) == 1) mem_rss = kb / 1024.0; } fclose(f); }
  f = fopen("/proc/meminfo", "r"); if (f) { char ln[200]; long av = -1, st = 0, sf = 0; while (fgets(ln, sizeof ln, f)) { long kb; if (sscanf(ln, "MemAvailable: %ld kB", &kb) == 1) av = kb; else if (sscanf(ln, "SwapTotal: %ld kB", &kb) == 1) st = kb; else if (sscanf(ln, "SwapFree: %ld kB", &kb) == 1) sf = kb; else if (sscanf(ln, "CmaFree: %ld kB", &kb) == 1) mem_cma = kb / 1024.0; } fclose(f); if (av >= 0) { mem_avail = av / 1024.0; if (mem_avail < mem_minav) mem_minav = mem_avail; } mem_swap = (st - sf) / 1024.0; } }
/* ---- 温度・電源の見はり(Pi本体の温度センサーと「電圧低下」の印)。 注意=1 / 危険=2。 危険のあいだは、ゲームを止めて 画面に警告を出す ---- */
static int h_level = 0, h_why = 0; static double h_temp = 0, h_volt = 0, h_amp = 0, h_t = -9999, h_lowv0 = 0; /* h_why: 1=高温 2=電圧 */
static void health_read(void){
  double now = nowms(); if (now - h_t < 2000) return; h_t = now;
  const char *ew = getenv("MJ_TEMP_WARN"), *ed = getenv("MJ_TEMP_DANGER"); double tw = ew ? atof(ew) : 75, td = ed ? atof(ed) : 82;
  double temp = 0; { FILE *f = fopen("/sys/class/thermal/thermal_zone0/temp", "r"); if (f) { long v; if (fscanf(f, "%ld", &v) == 1) temp = v / 1000.0; fclose(f); } }
  { const char *ft = getenv("MJ_FAKE_TEMP"); if (ft) temp = atof(ft); } /* 試験用 */
  long thr = 0; { FILE *f = fopen("/sys/devices/platform/soc/soc:firmware/get_throttled", "r"); if (f) { char b[40]; if (fgets(b, sizeof b, f)) thr = strtol(b, NULL, 0); fclose(f); } }
  int lowv = (thr & 1) != 0; if (lowv) { if (!h_lowv0) h_lowv0 = now; } else h_lowv0 = 0;
  int lv = 0, why = 0; if (temp >= tw) { lv = 1; why = 1; } if (thr & 12) { if (!lv) why = 1; lv = 1; } if (lowv) { lv = 1; why = 2; } if (temp >= td) { lv = 2; why = 1; } if (h_lowv0 && now - h_lowv0 >= 8000) { lv = 2; why = 2; }
  double volt = 0, amp = 0; { FILE *f = fopen("/dev/shm/mj_health.txt", "r"); struct stat st; if (f && fstat(fileno(f), &st) == 0 && time(NULL) - st.st_mtime < 8) { char ln[100]; int fl = 0; while (fgets(ln, sizeof ln, f)) { if (!strncmp(ln, "level=", 6)) fl = atoi(ln + 6); else if (!strncmp(ln, "volt=", 5)) volt = atof(ln + 5); else if (!strncmp(ln, "amp=", 4)) amp = atof(ln + 4); else if (!strncmp(ln, "why=", 4)) { if (fl > lv) { lv = fl; why = !strncmp(ln + 4, "LOWV", 4) ? 2 : 1; } } } } if (f) fclose(f); } /* OLED側(電圧電流計つき)の判断の方が重いときは、そちらに合わせる */
  if (lv != h_level) { char nm[80]; snprintf(nm, sizeof nm, "level %d→%d 温度%.0fC 電圧低下%d", h_level, lv, temp, lowv); bgm_log("health", 0, nm); }
  h_level = lv; h_why = why; h_temp = temp; h_volt = volt; h_amp = amp;
}
static JSValue j_free(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* 空きメモリが少ないとき: 1=画面の絵のキャッシュ(層)を捨てる 2=文字の絵を捨てる。 描いている最中は、何もしない */
  int m = n > 0 ? ai(c, a[0]) : 0; int cnt = 0; if (lay_in) return JS_NewInt32(c, 0);
  if (m & 1) for (int i = 0; i < 32; i++) if (lay[i]) { SDL_DestroyTexture(lay[i]); lay[i] = NULL; cnt++; }
  if (m & 2) { for (int i = 0; i < ntxt; i++) if (txts[i].tex) { SDL_DestroyTexture(txts[i].tex); txts[i].tex = NULL; cnt++; } ntxt = 0; txtnext = 0; }
  if (cnt > 0) { char nm[80]; snprintf(nm, sizeof nm, "メモリが少ないので、%s%sを捨てた(%d枚) 空き%.0fMB", (m & 1) ? "層" : "", (m & 2) ? "文字" : "", cnt, mem_avail); bgm_log("mem-free", 0, nm); } /* 1枚も捨てなかったときは 記録しない(ビデオ再生中に 空ぶりの行が 毎分ならぶ) */
  return JS_NewInt32(c, cnt); }
static JSValue j_health(JSContext *c, JSValueConst t, int n, JSValueConst *a){ health_read(); JSValue arr = JS_NewArray(c); JS_SetPropertyUint32(c, arr, 0, JS_NewInt32(c, h_level)); JS_SetPropertyUint32(c, arr, 1, JS_NewFloat64(c, h_temp)); JS_SetPropertyUint32(c, arr, 2, JS_NewInt32(c, h_why)); JS_SetPropertyUint32(c, arr, 3, JS_NewFloat64(c, h_volt)); JS_SetPropertyUint32(c, arr, 4, JS_NewFloat64(c, h_amp)); return arr; }
static void mem_watch(void){
  double now = nowms(); if (now - mem_t < 5000) return; mem_t = now; mem_read();
  if (now - mem_logt >= 30000) { mem_logt = now; double ck = 0, ik = 0, tk = 0, lk = 0; for (int i = 0; i < nsnd; i++) if (snds[i].ch) ck += snds[i].ch->alen; for (int i = 0; i < nimg; i++) ik += (double)imgs[i].w * imgs[i].h * 4; for (int i = 0; i < ntxt; i++) tk += (double)txts[i].w * txts[i].h * 4; for (int i = 0; i < 32; i++) if (lay[i]) lk += (double)W * H * 4;
    int top[3] = { -1, -1, -1 }; for (int i = 0; i < nimg; i++) { double a = (double)imgs[i].w * imgs[i].h; for (int k = 0; k < 3; k++) { if (top[k] < 0 || a > (double)imgs[top[k]].w * imgs[top[k]].h) { for (int m = 2; m > k; m--) top[m] = top[m - 1]; top[k] = i; break; } } }
    char big[200] = ""; for (int k = 0; k < 3; k++) if (top[k] >= 0) { char one[80]; const char *kn = imgs[top[k]].key; size_t kl = strlen(kn); snprintf(one, sizeof one, " %s=%.1f", kl > 26 ? kn + kl - 26 : kn, (double)imgs[top[k]].w * imgs[top[k]].h * 4 / 1048576); strncat(big, one, sizeof big - strlen(big) - 1); }
    char nm[460]; snprintf(nm, sizeof nm, "rss=%.0f avail=%.0f min=%.0f swap=%.0f cma=%.0f | 音=%.0f 絵=%.0f(%d枚) 文字=%.0f 層=%.0f 字体=%d | 大きい絵:%s", mem_rss, mem_avail, mem_minav, mem_swap, mem_cma, ck / 1048576, ik / 1048576, nimg, tk / 1048576, lk / 1048576, nfonts, big); bgm_log("memstat", mem_rss, nm); } }
static JSValue j_mem(JSContext *c, JSValueConst t, int n, JSValueConst *a){ mem_read(); JSValue arr = JS_NewArray(c); JS_SetPropertyUint32(c, arr, 0, JS_NewFloat64(c, mem_rss)); JS_SetPropertyUint32(c, arr, 1, JS_NewFloat64(c, mem_avail)); JS_SetPropertyUint32(c, arr, 2, JS_NewFloat64(c, mem_minav > 1e8 ? mem_avail : mem_minav)); JS_SetPropertyUint32(c, arr, 3, JS_NewFloat64(c, mem_swap)); JS_SetPropertyUint32(c, arr, 4, JS_NewInt32(c, nimg)); JS_SetPropertyUint32(c, arr, 5, JS_NewInt32(c, ntxt)); JS_SetPropertyUint32(c, arr, 6, JS_NewFloat64(c, mem_cma)); return arr; } /* [ゲームのメモリMB, 空きMB, これまでの最小の空きMB, スワップMB, 絵の数, 文字の数] */
static JSValue j_fails(JSContext *c, JSValueConst t, int n, JSValueConst *a){ return JS_NewInt32(c, g_texfail); }
static double psi_total(const char *path){ /* /proc/pressure の "some" の合計(ms): メモリ・SDカードの待ちで、動けなかった時間。 取れなければ -1 */
  FILE *f = fopen(path, "r"); if (!f) return -1; char l[200]; double r = -1; while (fgets(l, sizeof l, f)) if (!strncmp(l, "some", 4)) { char *t = strstr(l, "total="); if (t) r = atof(t + 6) / 1000.0; } fclose(f); return r; }
static void psi_log(void){ /* 1秒ごとに: メモリ・SDカードの待ちが 1秒のうち 200ms をこえたら、記録(音が止まる原因の調査用) */
  static double pm = -1, pi = -1; double m = psi_total("/proc/pressure/memory"), i = psi_total("/proc/pressure/io");
  if ((pm >= 0 && m - pm >= 200) || (pi >= 0 && i - pi >= 300)) { char nm[100]; snprintf(nm, sizeof nm, "メモリの待ち %.0fms / SDカードの待ち %.0fms (1秒のうち)", pm >= 0 && m >= 0 ? m - pm : 0, pi >= 0 && i >= 0 ? i - pi : 0); bgm_log("psi-stall", pm >= 0 && m >= 0 ? m - pm : 0, nm); }
  pm = m; pi = i; }
static void audio_gap_log(void){ if (g_diag) psi_log(); if (au_gap_max > 150) { double g = au_gap_max; au_gap_max = 0; bgm_log("audio-gap", g, "音を出す側が、こんなに呼ばれなかった(途切れ)"); } else au_gap_max = 0; } /* 1秒ごとに見て、長い間隔があれば記録 */
static void audio_watch(void){ /* 音が止まったとき(出口が壊れたとき)に、自分で開きなおす。 2秒、音を出す側が 動かなかったら。 ふだんは 使わない(MJ_AUDIOWATCH=1 で有効): ゲーム本体が数秒止まった直後にも、まちがって開きなおして、さらに止まることがあった */
  static int on = -1; if (on < 0) on = getenv("MJ_AUDIOWATCH") != NULL; if (!on) return;
  if (!audio_ok) return; double now = nowms(); { static int tst = 0; if (!tst && getenv("MJ_TEST_STALL") && now > 5000) { tst = 1; au_test_dead = 1; fprintf(stderr, "audio: (試験)音の出口が止まったことにします\n"); } } /* 試験用: MJ_TEST_STALL=1 で、5秒後に わざと止める */ if (!au_seen_t) { au_seen_t = now; au_seen = au_beat; return; }
  if (au_beat != au_seen) { au_seen = au_beat; au_seen_t = now; return; }
  if (now - au_seen_t < 2000 || now - au_last_try < 6000) return;
  au_last_try = now; au_reopens++; au_test_dead = 0; fprintf(stderr, "audio: 音が止まったので、開きなおします(%d回め)\n", au_reopens); bgm_log("audio-reopen", (double)au_reopens, "音が止まったので、開きなおした");
  int bg = bgms_active(); at_gen++; Mix_HookMusic(NULL, NULL); audio_ok = 0; Mix_CloseAudio(); SDL_QuitSubSystem(SDL_INIT_AUDIO);
  if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0 && audio_open_dev()) { audio_ok = 1; if (bg) Mix_HookMusic(bgms_hook, NULL); fprintf(stderr, "audio: 開きなおしました(%s)\n", SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?"); }
  else fprintf(stderr, "audio: 開きなおせませんでした: %s\n", SDL_GetError());
  au_seen_t = nowms(); au_seen = au_beat; }
static JSValue j_play(JSContext *c, JSValueConst t, int n, JSValueConst *a){
  if (!audio_ok) return JS_NewFloat64(c, 0);
  const char *p = JS_ToCString(c, a[0]); double v = 1.0; if (n > 1) JS_ToFloat64(c, &v, a[1]);
  Snd *e = getsnd(p); JS_FreeCString(c, p); if (!e) return JS_NewFloat64(c, 0);
  int chn = Mix_PlayChannel(-1, e->ch, 0); if (chn >= 0) Mix_Volume(chn, (int)(v * 128)); return JS_NewFloat64(c, e->len); }
static JSValue j_len(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (!audio_ok) return JS_NewFloat64(c, 0); const char *p = JS_ToCString(c, a[0]); Snd *e = getsnd(p); JS_FreeCString(c, p); return JS_NewFloat64(c, e ? e->len : 0); }
static JSValue j_stopall(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (audio_ok) Mix_HaltChannel(-1); return JS_UNDEFINED; }
/* ---- 声の「時刻つき予約」: 声の並び(名前・ロン・役・点数…)を、JSのタイマーでなく、別スレッドの時計で、きっちり鳴らす。
   画面を描くのに 0.3秒かかっても(JSのタイマーは 描き終わってからしか動かない)、声と声の間が あかない。 メニューを開いている間は 時計も止まる ---- */
#define NAT 64
typedef struct { Mix_Chunk *ch; int vol; double due; unsigned gen; int used; } AtItem;
static AtItem at_q[NAT]; static SDL_mutex *at_mu = NULL; static double at_clock = 0, at_last = 0; static volatile int at_paused = 0; static volatile unsigned at_gen = 0; static SDL_TimerID at_timer = 0; static int at_log = 0;
static Uint32 at_tick(Uint32 iv, void *u){
  SDL_LockMutex(at_mu); double now = nowms(), dt = now - at_last; at_last = now; if (!at_paused) at_clock += dt;
  for (int i = 0; i < NAT; i++) if (at_q[i].used) {
    if (at_q[i].gen != at_gen) { at_q[i].used = 0; continue; }
    if (!at_paused && at_q[i].due <= at_clock) { int chn = Mix_PlayChannel(-1, at_q[i].ch, 0); if (chn >= 0) Mix_Volume(chn, at_q[i].vol); if (at_log) fprintf(stderr, "at-play late=%.0fms ch=%d\n", at_clock - at_q[i].due, chn); at_q[i].used = 0; }
  }
  SDL_UnlockMutex(at_mu); return 10; }
static JSValue j_playat(JSContext *c, JSValueConst t, int n, JSValueConst *a){
  if (!audio_ok || n < 3) return JS_NewFloat64(c, 0);
  const char *p = JS_ToCString(c, a[0]); double v = 1.0, d = 0; JS_ToFloat64(c, &v, a[1]); JS_ToFloat64(c, &d, a[2]);
  Snd *e = getsnd(p); JS_FreeCString(c, p); if (!e) return JS_NewFloat64(c, 0);
  if (!at_mu) { at_mu = SDL_CreateMutex(); at_log = getenv("MJ_ATLOG") != NULL; at_last = nowms(); at_timer = SDL_AddTimer(10, at_tick, NULL); }
  SDL_LockMutex(at_mu); double cur = at_clock + (at_paused ? 0 : nowms() - at_last); int k = -1;
  for (int i = 0; i < NAT; i++) if (!at_q[i].used) { k = i; break; }
  if (k >= 0) { at_q[k].ch = e->ch; at_q[k].vol = (int)(v * 128); at_q[k].due = cur + (d < 1 ? 1 : d); at_q[k].gen = at_gen; at_q[k].used = 1; }
  SDL_UnlockMutex(at_mu); return JS_NewFloat64(c, e->len); }
static JSValue j_drop(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* snd.drop(頭の文字): その名前で始まる音を メモリから捨てる(長さは おぼえておく)。 鳴っている・予約中の音は 捨てない。 まだ残っている数を返す */
  const char *p = n > 0 ? JS_ToCString(c, a[0]) : NULL; int left = 0; if (!p || !*p) { if (p) JS_FreeCString(c, p); return JS_NewInt32(c, 0); } size_t L = strlen(p);
  if (at_mu) SDL_LockMutex(at_mu);
  for (int i = 0; i < nsnd; i++) if (snds[i].ch && !strncmp(snds[i].key, p, L)) { int busy = 0;
    if (at_mu) for (int k = 0; k < NAT; k++) if (at_q[k].used && at_q[k].ch == snds[i].ch) busy = 1;
    for (int k = Mix_AllocateChannels(-1) - 1; k >= 0 && !busy; k--) if (Mix_Playing(k) && Mix_GetChunk(k) == snds[i].ch) busy = 1;
    if (busy) left++; else { Mix_FreeChunk(snds[i].ch); snds[i].ch = NULL; } }
  if (at_mu) SDL_UnlockMutex(at_mu); JS_FreeCString(c, p); return JS_NewInt32(c, left); }
static JSValue j_cancelat(JSContext *c, JSValueConst t, int n, JSValueConst *a){ at_gen++; return JS_UNDEFINED; } /* 予約を ぜんぶ やめる */
static JSValue j_pause(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (audio_ok) Mix_Pause(-1); at_paused = 1; return JS_UNDEFINED; } /* いま鳴っている声・効果音を一時停止(メニューを開いたとき) */
static JSValue j_resume(JSContext *c, JSValueConst t, int n, JSValueConst *a){ if (audio_ok) Mix_Resume(-1); at_paused = 0; return JS_UNDEFINED; }
static int bgms_open(const char *path, int loop); static void bgms_close(void); static int bgms_active(void); static int bgms_failed(void); static int bgms_underruns(void); static int bgms_ms(void); /* video.h にある、BGM先読み再生 */
static int bgm_want = 0, bgm_loop = 1, bgm_restarts = 0; static double bgm_load_max = 0; static char bgm_path[1400];
static void bgm_log(const char *what, double ms, const char *path); /* あとで定義 */
static SDL_mutex *mu_bgm; /* 曲の切りかえと、止まったときの やりなおしが 同時に ならないように */
static void do_music_body(const char *p, int loop);
static void do_music(const char *p, int loop){ if (mu_bgm) SDL_LockMutex(mu_bgm); do_music_body(p, loop); if (mu_bgm) SDL_UnlockMutex(mu_bgm); }
static void do_music_body(const char *p, int loop){ /* 曲を切りかえる本体(別スレッドで 動かす: 曲を開く・前の曲を止める間、本体の画面とボタンが 止まらないように) */
  if (bgm) { Mix_HaltMusic(); Mix_FreeMusic(bgm); bgm = NULL; } bgms_close(); bgm_want = 0;
  if (p && *p) { char full[1400]; snprintf(full, sizeof full, "%s/%s", root, p); double t0 = nowms();
    { size_t fl = strlen(full); if (fl > 4 && !strcmp(full + fl - 4, ".mp3") && !getenv("MJ_NOWAV")) { char alt[1400]; snprintf(alt, sizeof alt, "%.*s.wav", (int)(fl - 4), full); if (access(alt, R_OK) == 0) snprintf(full, sizeof full, "%s", alt); } } /* 同じ名前の .wav(tools/make_bgm_wav.sh で作る、展開のいらない BGM)があれば、そちらを使う */
    if (!getenv("MJ_BGM_OLD") && bgms_open(full, loop)) { double lt = nowms() - t0; if (lt > bgm_load_max) bgm_load_max = lt; if (lt >= 80) bgm_log("bgm-open", lt, p); bgm_want = 2; bgm_loop = loop; snprintf(bgm_path, sizeof bgm_path, "%s", p); return; } /* 先読み再生(ふだんは、こちら) */ bgm = Mix_LoadMUS(full); double lt = nowms() - t0; if (lt > bgm_load_max) bgm_load_max = lt; if (lt >= 80) bgm_log("bgm-load", lt, p);
    if (!bgm) fprintf(stderr, "bgm? %s (%s)\n", full, Mix_GetError()); else { Mix_PlayMusic(bgm, loop ? -1 : 1); bgm_want = 1; bgm_loop = loop; snprintf(bgm_path, sizeof bgm_path, "%s", p); } }
}
static SDL_mutex *mu_req; static SDL_cond *cv_req; static SDL_Thread *th_req; static char req_path[1400]; static int req_loop, req_pend;
static int music_mgr(void *u){ /* 曲の切りかえを うけつける スレッド(いちばん新しい注文だけ 処理する) */
  setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 3);
  for (;;) { SDL_LockMutex(mu_req); while (!req_pend) SDL_CondWait(cv_req, mu_req);
    char p[1400]; int loop = req_loop; snprintf(p, sizeof p, "%s", req_path); req_pend = 0; SDL_UnlockMutex(mu_req);
    do_music(p, loop); }
  return 0; }
static JSValue j_music(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* すぐに 戻る(曲を開く仕事は music_mgr スレッドが する) */
  if (!audio_ok) return JS_UNDEFINED;
  const char *p = JS_ToCString(c, a[0]); int loop = n > 1 ? JS_ToBool(c, a[1]) : 1;
  if (!th_req) { mu_bgm = SDL_CreateMutex(); mu_req = SDL_CreateMutex(); cv_req = SDL_CreateCond(); th_req = SDL_CreateThread(music_mgr, "bgmmgr", NULL); }
  SDL_LockMutex(mu_req); snprintf(req_path, sizeof req_path, "%s", p ? p : ""); req_loop = loop; req_pend = 1; SDL_CondSignal(cv_req); SDL_UnlockMutex(mu_req);
  JS_FreeCString(c, p); return JS_UNDEFINED; }
static JSValue j_musicinfo(JSContext *c, JSValueConst t, int n, JSValueConst *a){ JSValue arr = JS_NewArray(c); JS_SetPropertyUint32(c, arr, 0, JS_NewInt32(c, audio_ok && bgm_want ? (bgm_want == 2 ? (bgms_active() ? 1 : 0) : (Mix_PlayingMusic() ? 1 : 0)) : -1)); JS_SetPropertyUint32(c, arr, 1, JS_NewInt32(c, bgm_restarts)); JS_SetPropertyUint32(c, arr, 2, JS_NewInt32(c, (int)bgm_load_max)); JS_SetPropertyUint32(c, arr, 3, JS_NewInt32(c, bgm_want == 2 ? bgms_underruns() : 0)); JS_SetPropertyUint32(c, arr, 4, JS_NewInt32(c, bgm_want == 2 ? bgms_ms() : -1)); return arr; }
static JSValue j_mvol(JSContext *c, JSValueConst t, int n, JSValueConst *a){ double v = 1; JS_ToFloat64(c, &v, a[0]); if (v < 0) v = 0; if (v > 1) v = 1; g_vvol = (int)(v * 128); { double ms = n > 1 ? ({ double q = 0; JS_ToFloat64(c, &q, a[1]); q; }) : 0; g_vtgt = (float)v; if (ms > 5) { g_vstep = (float)(fabs(v - g_vcur) / (44.1 * ms)); if (g_vstep <= 0) g_vstep = 1.0f; } else { g_vcur = (float)v; g_vstep = 0; } } if (audio_ok) Mix_VolumeMusic((int)(v * 128)); return JS_UNDEFINED; }
static JSValue j_readtext(JSContext *c, JSValueConst t, int n, JSValueConst *a){ const char *p = JS_ToCString(c, a[0]); char full[1400]; if (p[0] == '/') snprintf(full, sizeof full, "%s", p); else snprintf(full, sizeof full, "%s/%s", root, p); JS_FreeCString(c, p); FILE *f = fopen(full, "rb"); if (!f) return JS_NULL; fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET); char *b = malloc(L + 1); fread(b, 1, L, f); b[L] = 0; fclose(f); JSValue v = JS_NewString(c, b); free(b); return v; }
static JSValue j_diag(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* 調査用の記録の オン/オフ(ゲームの 設定→記録 から)。 引数なし=いまの状態。 ~/mjdata/diag の有無で 次の起動にも 引きつぐ */
  if (n > 0) { int on = JS_ToBool(c, a[0]); char fp[1500]; snprintf(fp, sizeof fp, "%s/diag", datadir); if (on) { FILE *f = fopen(fp, "w"); if (f) fclose(f); } else remove(fp); g_diag = on; }
  return JS_NewBool(c, g_diag); }
static void bgm_log(const char *what, double ms, const char *path);
static JSValue j_evlog(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* ゲーム(JS)から 調べる用の記録を 1行 書く(~/mjdata/diag があるときだけ) */
  if (!g_diag || n < 1) return JS_UNDEFINED; const char *k = JS_ToCString(c, a[0]); const char *d = n > 2 ? JS_ToCString(c, a[2]) : NULL; double ms = 0; if (n > 1) JS_ToFloat64(c, &ms, a[1]);
  if (k) bgm_log(k, ms, d ? d : ""); if (k) JS_FreeCString(c, k); if (d) JS_FreeCString(c, d); return JS_UNDEFINED; }
static JSValue j_evscene(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* いまの場面を 知らせる(記録に そえる) */
  const char *k = n > 0 ? JS_ToCString(c, a[0]) : NULL; snprintf(g_scene, sizeof g_scene, "%s", k ? k : ""); if (k) JS_FreeCString(c, k); return JS_UNDEFINED; }
static JSValue j_logclear(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* 記録(events.log・stall.log とその .old)を 消す */
  static const char *nm[] = { "events.log", "events.log.old", "stall.log", "stall.log.old" }; char p[1500];
  for (int i = 0; i < 4; i++) { snprintf(p, sizeof p, "%s/%s", datadir, nm[i]); remove(p); } return JS_UNDEFINED; }
#include "video.h"

/* ---- 起動時の読み込み: 画像と効果音を先に読み、「起動中」の画面に進み具合を出す(初回プレイ中の、読み込みによる止まりを避ける) ---- */
static int cmpstr(const void *a, const void *b){ return strcmp(*(char *const *)a, *(char *const *)b); }
static int listdir(const char *sub, const char *ext, char **out, int max, int n){
  char d[1400]; snprintf(d, sizeof d, "%s/%s", root, sub); DIR *dp = opendir(d); if (!dp) return n;
  struct dirent *de; while ((de = readdir(dp)) && n < max) { size_t L = strlen(de->d_name), E = strlen(ext); if (L > E && !strcmp(de->d_name + L - E, ext)) { char p[300]; snprintf(p, sizeof p, "%s/%s", sub, de->d_name); out[n++] = strdup(p); } }
  closedir(dp); return n; }
static void boot_status(void){ /* 起動中のあいだも、OLEDに「起動中」を知らせる(前の「電源を切ってね」が残らないように)。 1秒に1回まで */
  static double last = -9999; double now = nowms(); if (g_status_js || now - last < 900) return; last = now;
  const char *fp = getenv("MJ_OLED_FILE") ? getenv("MJ_OLED_FILE") : "/dev/shm/mj_oled.txt"; char tmp[300]; snprintf(tmp, sizeof tmp, "%s.tmp", fp);
  FILE *f = fopen(tmp, "w"); if (f) { fprintf(f, "scene=起動中\npose=hello\nmsg=\nup=%d\n", (int)(now / 1000)); fclose(f); rename(tmp, fp); } }
static int boot_status_thread(void *u){ while (!g_status_js) { boot_status(); SDL_Delay(500); } return 0; }
static void loading_screen(int done, int total){
  boot_status();
  SDL_SetRenderTarget(ren, NULL); SDL_SetRenderDrawColor(ren, 14, 60, 44, 255); SDL_RenderClear(ren);
  int w, h; SDL_Texture *bg = getimg("img/boot.webp", &w, &h);
  if (bg) { SDL_Rect d = { 0, 0, W, H }; SDL_RenderCopy(ren, bg, NULL, &d); }
  else { SDL_Texture *t = gettext("麻雀ゲーム 起動中", 40, 255, 240, 200, &w, &h); if (t) { SDL_Rect d = { (W - w) / 2, 130, w, h }; SDL_RenderCopy(ren, t, NULL, &d); } }
  { SDL_SetRenderDrawColor(ren, 196, 160, 84, 255); SDL_Rect fr = { (W - 360) / 2 - 3, 293, 366, 26 }; SDL_RenderFillRect(ren, &fr); } /* 棒の溝: 金色のふち + 暗い地(どこまでで100%か 見えるように) */
  SDL_SetRenderDrawColor(ren, 6, 20, 14, 255); SDL_Rect bar = { (W - 360) / 2, 296, 360, 20 }; SDL_RenderFillRect(ren, &bar);
  SDL_SetRenderDrawColor(ren, 222, 184, 96, 255); SDL_Rect fg = { (W - 360) / 2, 296, total ? 360 * 70 * done / total / 100 : 0, 20 } /* 画像・音の読み込みは 棒の前の70%。 残り30%は JS 側の準備 */; SDL_RenderFillRect(ren, &fg);
  SDL_RenderPresent(ren); }
/* 起動の読み込みが 止まったときの見はり: 1つのファイルに 20秒以上かかったら、どのファイルかを crash.log に書いて、自分で落ちる(→ kiosk.sh が 自動で やりなおす)。 実機で 60% あたりで 固まったことがあり、原因の記録が なかったため */
extern const char *crash_dir;
static volatile int g_pre_on = 0; static volatile double g_pre_t = 0; static char g_pre_cur[256];
static int pre_watch_thread(void *u){ (void)u; while (g_pre_on) { SDL_Delay(1000); if (g_pre_on && nowms() - g_pre_t > 20000) {
    char p[1500]; snprintf(p, sizeof p, "%s/crash.log", crash_dir ? crash_dir : "/tmp"); int fd = open(p, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { char m[400]; int n = snprintf(m, sizeof m, "boot-stuck 20s+ at: %s\n", g_pre_cur); (void)!write(fd, m, n); fsync(fd); close(fd); }
    if (!strncmp(g_pre_cur, "warm", 4)) { char nf[1500]; snprintf(nf, sizeof nf, "%s/nowarm", crash_dir ? crash_dir : "/tmp"); int nfd = open(nf, O_WRONLY | O_CREAT, 0644); if (nfd >= 0) close(nfd); } /* 先読みで止まったときは、次の起動から 先読みをしない(止まりつづけて 起動できなくなるのを防ぐ) */
    abort(); } } return 0; }
static void preload(void){
  static char *list[1200]; int n = 0;
  n = listdir("img", ".webp", list, 1200, n); n = listdir("img/tiles", ".webp", list, 1200, n); n = listdir("img/dice", ".webp", list, 1200, n); n = listdir("img/map", ".webp", list, 1200, n); n = listdir("img/certface", ".webp", list, 1200, n); n = listdir("img/t44", ".webp", list, 1200, n); n = listdir("img/t26", ".webp", list, 1200, n); n = listdir("img/chars", ".webp", list, 1200, n); n = listdir("img/chars/face", ".webp", list, 1200, n);
  n = listdir("img/you", ".webp", list, 1200, n); n = listdir("img/sil", ".webp", list, 1200, n); n = listdir("img/peek", ".webp", list, 1200, n); n = listdir("img/teacher", ".webp", list, 1200, n); n = listdir("img/video", ".webp", list, 1200, n); n = listdir("audio/yk", ".mp3", list, 1200, n); n = listdir("audio/voice", ".mp3", list, 1200, n); /* 声(読み上げ・掛け声)は、はじめて鳴らすときの読みこみで 出だしが切れるので、先に全部読む */ /* ビデオ一覧のサムネイル(はじめて見るとき、読みこみでカーソルが遅れないように) */
  { const char *st = getenv("MJ_STYLE"); if (st && !strcmp(st, "old")) n = listdir("img/zunda", ".webp", list, 1200, n); else { n = listdir("img/uk", ".webp", list, 1200, n); n = listdir("img/uk/chars/face", ".webp", list, 1200, n); n = listdir("img/uk/zunda", ".webp", list, 1200, n); } } /* 浮世絵版(ふだん) / MJ_STYLE=old で、前のバージョンの絵 */
  int nimgs = n; n = listdir("audio/sfx", ".wav", list, 1200, n);
  qsort(list, n, sizeof(char *), cmpstr);
  double t0 = nowms(); int last = -1;
  g_pre_t = t0; g_pre_on = 1; { SDL_Thread *wt = SDL_CreateThread(pre_watch_thread, "prewatch", NULL); if (wt) SDL_DetachThread(wt); }
  for (int i = 0; i < n; i++) {
    g_pre_t = nowms(); snprintf(g_pre_cur, sizeof g_pre_cur, "%s", list[i]);
    if (strstr(list[i], "/certface/") || strstr(list[i], "/tenbo_")) continue;
    if (!strncmp(list[i], "audio/yk/m_", 11) || !strncmp(list[i], "audio/yk/mh_", 12)) continue; /* 地図でしか使わない声(国の名前など。 広げると 17MB)は、地図を開いたときに 読む */
    if (!getenv("MJ_EAGER")) { /* 使う場面が決まっている大きな絵は、起動のときに読まない(メモリを節約)。 場面に入る前に、JS側が 少しずつ先に読む(nui.js の 先読みの管理) */
      const char *q = list[i]; int old = (getenv("MJ_STYLE") && !strcmp(getenv("MJ_STYLE"), "old")); int youold = (getenv("MJ_YOU") && !strcmp(getenv("MJ_YOU"), "old"));
      if (strstr(q, "img/video/") || strstr(q, "img/map/") || !strcmp(q, "img/cert.webp") || !strcmp(q, "img/credits.webp")) continue;
      if (!old && (strstr(q, "img/chars/face/") || (!strncmp(q, "img/chars/", 10) && !strstr(q, "/face/")))) continue; /* 浮世絵版では、ふつうの顔(img/uk/chars/face)を使う。 全身の絵は 使わない */
      if (!youold && strstr(q, "img/you/")) continue;
      if (!old && !strcmp(q, "img/title_art.webp")) continue; /* 浮世絵版は img/uk/title_art.webp を使う */
    } /* 認定証の紙・ハンコ・顔(01)は先に読む(はじめて出すとき、画面が止まって ハンコのアニメが切れるため) */ /* 実機では使わない絵は、読まない(起動を速く) */
    size_t L = strlen(list[i]); if (L > 4 && (!strcmp(list[i] + L - 4, ".wav") || !strcmp(list[i] + L - 4, ".mp3"))) { if (audio_ok) (void)getsnd(list[i]); } else getimg(list[i], NULL, NULL);
    SDL_PumpEvents(); int pc = i * 20 / (n ? n : 1); if (pc != last) { last = pc; loading_screen(i, n); }
  }
  (void)nimgs;
  { char fp[1400]; snprintf(fp, sizeof fp, "%s/fonts.txt", datadir); FILE *ff = fopen(fp, "r"); int sz, k = 0; double tf0 = nowms();
    if (ff) { while (k < 120 && fscanf(ff, "%d", &sz) == 1) { g_pre_t = nowms(); snprintf(g_pre_cur, sizeof g_pre_cur, "font %d", sz); (void)getfont(sz); k++; SDL_PumpEvents(); } fclose(ff); }
    printf("fonts: %d opened, %.0fms\n", k, nowms() - tf0); font_rec = 1; } /* 前に使った大きさの字を、先に開いておく(はじめて使うとき、1秒近く止まるため) */
  { /* タイトルで すぐ鳴らす曲(ホーム)を、先に 1回 読んでおく(SDカードから はじめて読むのに 0.5秒ほど かかるため。 読んだものは OS が おぼえておく) */
    char fp[1400]; snprintf(fp, sizeof fp, "%s/audio/home.mp3", root); FILE *hf = fopen(fp, "rb"); if (hf) { static char hb[65536]; while (fread(hb, 1, sizeof hb, hf) == sizeof hb) { } fclose(hf); } }
  g_pre_on = 0;
  loading_screen(n, n); printf("preload: %d files, %.0fms\n", n, nowms() - t0); fflush(stdout);
  for (int i = 0; i < n; i++) free(list[i]);
}
static JSValue j_bootwatch(JSContext *c, JSValueConst t, int n, JSValueConst *a){ /* gfx.bootWatch(名前): JS側の起動の準備が 20秒以上 止まったら、名前を crash.log に書いて 自分で落ちる(自動で やりなおす)。 名前が空なら 見はりを終える */
  const char *s = n > 0 ? JS_ToCString(c, a[0]) : NULL; if (!s || !*s) { g_pre_on = 0; if (s) JS_FreeCString(c, s); return JS_UNDEFINED; }
  snprintf(g_pre_cur, sizeof g_pre_cur, "%s", s); g_pre_t = nowms(); JS_FreeCString(c, s);
  if (!g_pre_on) { g_pre_on = 1; SDL_Thread *wt = SDL_CreateThread(pre_watch_thread, "prewatch", NULL); if (wt) SDL_DetachThread(wt); }
  return JS_UNDEFINED; }



static char *readfile(const char *p, size_t *n){ FILE *f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET); char *b = malloc(L + 1); fread(b, 1, L, f); b[L] = 0; fclose(f); *n = L; return b; }

/* ---- セーブの置き場(microSDなど): 環境変数 MJ_DATA、なければ ~/mjdata。save_<連番>.json を、最新から数件ぶん持つ。書くときは、別名で書いてから名前を変える(途中で電源が切れても、前のものは壊れない) ---- */
static void initdata(void){ const char *d = getenv("MJ_DATA"); if (d && *d) { strncpy(datadir, d, sizeof datadir - 1); save_in_data = 1; } else { const char *h = getenv("HOME"); snprintf(datadir, sizeof datadir, "%s/mjdata", h ? h : "."); } char cmd[1300]; snprintf(cmd, sizeof cmd, "mkdir -p '%s'", datadir); if (system(cmd)) {} }
typedef struct { char p[1500], q[1520]; char *s; } SaveJob;
/* 別の名前に 書いてから、名前を 置きかえる。 専用機(セーブ先が SDカードの boot = vfat)では、いつコンセントを 抜かれても こわれないよう、
   中身を SDカードへ 送りきってから(fsync)置きかえる。 ふつうの置き場(ext4)では しない: 数秒 止まり、画像・音の読みこみまで 待たされるため。上書きの rename は、ext4 が データを先に書いてくれる */
static void save_put(SaveJob *j, int bak){
  FILE *f = fopen(j->q, "wb"); int ok = 0;
  if (f && j->s) { size_t L = strlen(j->s); ok = fwrite(j->s, 1, L, f) == L; if (fflush(f)) ok = 0; if (ok && save_in_data && fsync(fileno(f))) ok = 0; }
  if (f && fclose(f)) ok = 0;
  if (ok) { if (bak && save_in_data) { char b[1520]; snprintf(b, sizeof b, "%s.bak", j->p); rename(j->p, b); } rename(j->q, j->p);
    if (save_in_data) { int dd = open(datadir, O_RDONLY | O_DIRECTORY); if (dd >= 0) { syncfs(dd); fsync(dd); close(dd); } } } /* 名前の付けかえも、すぐ SDカードへ。 FAT では 付けかえが 30秒ほど メモリに残り、その間に コンセントを抜くと 1つ前の成績に 戻っていた(クイズの点が消えた) */
  free(j->s); free(j); }
/* 局のセーブ(save_<連番>.json)の 書きこみ・削除は、ぜんぶ 1本の別スレッド(save_mgr)が 順番に する。 本体は 絶対に 待たない:
   前は「前のセーブが終わるまで」本体が待ったので、SDカードが 固まると、局の結果のあとで 画面もボタンも 止まったままになった。 一覧(番号)は メモリに持ち、書きおわっていない中身は 列から読む */
#define NSLOTSEQ 256
typedef struct SlotJob { struct SlotJob *next; int seq; char *s; /* NULL = 消す */ } SlotJob;
static SDL_mutex *sl_mu = NULL; static SDL_cond *sl_cv = NULL; static SlotJob *sl_head = NULL;
static int sl_seq[NSLOTSEQ], sl_n = -1; /* いまあるセーブの番号(新しい順)。 -1 = まだ SDカードを 見ていない */
static void slot_path(char *p, size_t n, int seq){ snprintf(p, n, "%s/save_%d.json", datadir, seq); }
static int save_mgr(void *u){ (void)u;
  for (;;) { SDL_LockMutex(sl_mu); while (!sl_head) SDL_CondWait(sl_cv, sl_mu); SlotJob *q = sl_head; SDL_UnlockMutex(sl_mu); /* 書いている間も 列の先頭に 残しておく(読むときに 中身を返せるように) */
    char p[1500]; slot_path(p, sizeof p, q->seq);
    if (!q->s) remove(p);
    else { SaveJob *j = (SaveJob *)calloc(1, sizeof *j); if (j) { snprintf(j->p, sizeof j->p, "%s", p); snprintf(j->q, sizeof j->q, "%s.tmp", p); j->s = strdup(q->s); save_put(j, 0); } }
    SDL_LockMutex(sl_mu); sl_head = q->next; SDL_UnlockMutex(sl_mu); free(q->s); free(q); }
  return 0; }
static void slot_scan(void){ /* はじめの1回だけ、SDカードの一覧を 読む */
  if (!sl_mu) { sl_mu = SDL_CreateMutex(); sl_cv = SDL_CreateCond(); } if (sl_n >= 0) return; sl_n = 0;
  DIR *dp = opendir(datadir); if (!dp) return; struct dirent *de;
  while ((de = readdir(dp)) && sl_n < NSLOTSEQ) { int q; char tail[8]; if (sscanf(de->d_name, "save_%d.%7s", &q, tail) == 2 && !strcmp(tail, "json")) sl_seq[sl_n++] = q; }
  closedir(dp); for (int i = 0; i < sl_n; i++) for (int j = i + 1; j < sl_n; j++) if (sl_seq[j] > sl_seq[i]) { int x = sl_seq[i]; sl_seq[i] = sl_seq[j]; sl_seq[j] = x; } }
static void slot_forget(int seq){ for (int i = 0; i < sl_n; i++) if (sl_seq[i] == seq) { memmove(sl_seq + i, sl_seq + i + 1, (sl_n - i - 1) * sizeof sl_seq[0]); sl_n--; return; } }
static int slot_post(int seq, char *s){ /* 列に 足す(すぐ戻る)。 消すときは、まだ始めていない 同じ番号の書きこみも やめる(SDカードが 固まっている間も、列に残る中身は いまある数件だけ) */
  static SDL_Thread *th = NULL; SlotJob *n = (SlotJob *)calloc(1, sizeof *n); if (!n) { free(s); return 0; } n->seq = seq; n->s = s;
  SDL_LockMutex(sl_mu); SlotJob **t = &sl_head; int first = 1; for (; *t; t = &(*t)->next, first = 0) if (!first && !s && (*t)->s && (*t)->seq == seq) { free((*t)->s); (*t)->s = NULL; }
  *t = n; SDL_CondSignal(sl_cv); SDL_UnlockMutex(sl_mu);
  if (!th) { th = SDL_CreateThread(save_mgr, "savemgr", NULL); if (!th) return 0; } return 1; }
static void save_wait(void) { if (!sl_mu) return; for (;;) { SDL_LockMutex(sl_mu); int b = sl_head != NULL; SDL_UnlockMutex(sl_mu); if (!b) return; SDL_Delay(5); } } /* ゲームを終えるときだけ: 書きおわるまで待つ */
static JSValue j_slotlist(JSContext *c, JSValueConst t, int n, JSValueConst *a){
  slot_scan(); JSValue arr = JS_NewArray(c); for (int i = 0; i < sl_n; i++) JS_SetPropertyUint32(c, arr, i, JS_NewInt32(c, sl_seq[i])); return arr; }
static JSValue j_slotload(JSContext *c, JSValueConst t, int n, JSValueConst *a){
  slot_scan(); int seq = ai(c, a[0]); char *m = NULL; SDL_LockMutex(sl_mu); for (SlotJob *q = sl_head; q; q = q->next) if (q->seq == seq && q->s) { free(m); m = strdup(q->s); } SDL_UnlockMutex(sl_mu);
  if (m) { JSValue v = JS_NewString(c, m); free(m); return v; } /* まだ書きおわっていない */
  char p[1500]; slot_path(p, sizeof p, seq); size_t L; char *b = readfile(p, &L); if (!b) return JS_NULL; JSValue v = JS_NewString(c, b); free(b); return v; }
static SDL_Thread *save2_th = NULL; /* 設定などの保存(save.json): これも別スレッド。SDカードを待たせて、画面を止めない */
static SDL_atomic_t save2_busy;
static int save2_run(void *u) { save_put((SaveJob *)u, 1); SDL_AtomicSet(&save2_busy, 0); return 0; }
static void save2_wait(void) { if (save2_th) { SDL_WaitThread(save2_th, NULL); save2_th = NULL; } }
static JSValue j_save(JSContext *c, JSValueConst t, int n, JSValueConst *a){
  if (n > 1 && SDL_AtomicGet(&save2_busy)) return JS_FALSE; /* 前の保存が まだ終わっていない: 待たずに false を返す(JS が あとで もう一度 よぶ) */
  SaveJob *j = (SaveJob *)calloc(1, sizeof *j); if (!j) return JS_UNDEFINED;
  savejson_path(j->p, sizeof j->p); snprintf(j->q, sizeof j->q, "%s.tmp", j->p);
  const char *s = JS_ToCString(c, a[0]); if (!s) { free(j); return JS_UNDEFINED; } j->s = strdup(s); JS_FreeCString(c, s);
  save2_wait(); SDL_AtomicSet(&save2_busy, 1); save2_th = SDL_CreateThread(save2_run, "save2", j); if (!save2_th) save2_run(j);
  return JS_UNDEFINED; }
static JSValue j_slotsave(JSContext *c, JSValueConst t, int n, JSValueConst *a){
  slot_scan(); int seq = ai(c, a[0]); const char *s = JS_ToCString(c, a[1]); if (!s) return JS_NewBool(c, 0); char *d = strdup(s); JS_FreeCString(c, s); if (!d || !slot_post(seq, d)) return JS_NewBool(c, 0);
  slot_forget(seq); if (sl_n == NSLOTSEQ) sl_n--; int i = 0; while (i < sl_n && sl_seq[i] > seq) i++; memmove(sl_seq + i + 1, sl_seq + i, (sl_n - i) * sizeof sl_seq[0]); sl_seq[i] = seq; sl_n++;
  return JS_NewBool(c, 1); }
static JSValue j_slotdel(JSContext *c, JSValueConst t, int n, JSValueConst *a){ slot_scan(); int seq = ai(c, a[0]); slot_forget(seq); slot_post(seq, NULL); return JS_UNDEFINED; }
static JSValue j_shanten(JSContext *c, JSValueConst t, int n, JSValueConst *a){ int cc[34]; for (int i = 0; i < 34; i++) { JSValue v = JS_GetPropertyUint32(c, a[0], i); int32_t x = 0; JS_ToInt32(c, &x, v); JS_FreeValue(c, v); cc[i] = x; } return JS_NewInt32(c, sh_std(cc, ai(c, a[1]))); }
static void dump_err(JSContext *c){ JSValue e = JS_GetException(c); const char *m = JS_ToCString(c, e); JSValue st = JS_GetPropertyStr(c, e, "stack"); const char *ss = JS_ToCString(c, st); fprintf(stderr, "JS ERR: %s\n%s\n", m ? m : "?", ss ? ss : ""); { static double lt = 0; double nw = nowms(); if (nw - lt > 3000) { lt = nw; char nm[400]; const char *l1 = ss ? ss : ""; snprintf(nm, sizeof nm, "%.100s | %.200s", m ? m : "?", l1); for (char *q = nm; *q; q++) if (*q == '\n') *q = ' '; bgm_log("js-error", 0, nm); } } }
static double lap_job = 0; /* この1周で、裏の続きの処理(async の続き)に かかった時間 */
static void jobs(void){ double j0 = nowms(); JSContext *c1; int r; do { r = JS_ExecutePendingJob(rt, &c1); if (r < 0) dump_err(c1); } while (r > 0); lap_job += nowms() - j0; }
static void rejected(JSContext *c, JSValueConst p, JSValueConst reason, JS_BOOL handled, void *o){ if (handled) return; const char *m = JS_ToCString(c, reason); JSValue st = JS_GetPropertyStr(c, reason, "stack"); const char *ss = JS_ToCString(c, st); fprintf(stderr, "UNHANDLED: %s\n%s\n", m ? m : "?", ss ? ss : ""); }
static int evalfile(const char *p){ size_t n; char *s = readfile(p, &n); if (!s) { fprintf(stderr, "cannot read %s\n", p); return 1; }
  JSValue v = JS_Eval(ctx, s, n, p, JS_EVAL_TYPE_GLOBAL); free(s); if (JS_IsException(v)) { dump_err(ctx); return 2; } JS_FreeValue(ctx, v); jobs(); return 0; }
static double key_block_until = 0; /* 起動のあいだ(進捗バー)に押されたボタンを、タイトルが出たとたんに受けつけない */
static void callkey(const char *k){ if (nowms() < key_block_until) return; if (!key_t0) key_t0 = nowms(); JSValue g = JS_GetGlobalObject(ctx); JSValue f = JS_GetPropertyStr(ctx, g, "__key"); JSValue a = JS_NewString(ctx, k); JSValue r = JS_Call(ctx, f, g, 1, &a); if (JS_IsException(r)) dump_err(ctx); JS_FreeValue(ctx, r); JS_FreeValue(ctx, a); JS_FreeValue(ctx, f); JS_FreeValue(ctx, g); jobs(); }
static int callframe(void){ JSValue g = JS_GetGlobalObject(ctx); JSValue f = JS_GetPropertyStr(ctx, g, "__frame"); JSValue a = JS_NewFloat64(ctx, nowms()); JSValue r = JS_Call(ctx, f, g, 1, &a); int d = 0; if (JS_IsException(r)) dump_err(ctx); else d = JS_ToBool(ctx, r); JS_FreeValue(ctx, r); JS_FreeValue(ctx, a); JS_FreeValue(ctx, f); JS_FreeValue(ctx, g); jobs(); return d; }

static void reg(JSValue o, const char *name, JSCFunction *f, int n){ JS_SetPropertyStr(ctx, o, name, JS_NewCFunction(ctx, f, name, n)); }
static const char *findfont(void){
  static const char *c[] = { "/usr/share/fonts/opentype/noto/NotoSansCJK-Medium.ttc", "/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc", "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/usr/share/fonts/opentype/ipafont-gothic/ipag.ttf", "/usr/share/fonts/truetype/fonts-japanese-gothic.ttf", "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/usr/share/fonts/truetype/takao-gothic/TakaoGothic.ttf", NULL };
  for (int i = 0; c[i]; i++) { FILE *f = fopen(c[i], "rb"); if (f) { fclose(f); return c[i]; } } return NULL; }

static int swapab = 1; static JSValue j_swapab(JSContext *c, JSValueConst t, int n, JSValueConst *a){ swapab = ai(c,a[0]); return JS_UNDEFINED; }
static int held = 0; static double held_next = 0; static const char *HELD[5] = { "", "left", "right", "up", "down" }; /* 押しっぱなしの連続移動 */
static void setheld(int d){ held = d; held_next = nowms() + 380; }
static int axisdir[2] = { 0, 0 }; static int jb[32]; static double menu_t0 = 0;
static void joyaxis(int axis, int v){ int d = v > 16000 ? 1 : v < -16000 ? -1 : 0; if (axis > 1) return; if (d != axisdir[axis]) { axisdir[axis] = d; if (d) { callkey(axis == 0 ? (d > 0 ? "right" : "left") : (d > 0 ? "down" : "up")); setheld(axis == 0 ? (d > 0 ? 2 : 1) : (d > 0 ? 4 : 3)); } else held = 0; } }

static void handle_event(SDL_Event *ep){
  SDL_Event e = *ep;
  if (e.type == SDL_QUIT) quitf = 1;
  else if (e.type == SDL_JOYDEVICEADDED) SDL_JoystickOpen(e.jdevice.which);
  else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
    switch (e.key.keysym.sym) {
      case SDLK_LEFT: callkey("left"); setheld(1); break; case SDLK_RIGHT: callkey("right"); setheld(2); break; case SDLK_UP: callkey("up"); setheld(3); break; case SDLK_DOWN: callkey("down"); setheld(4); break;
      case SDLK_RETURN: case SDLK_SPACE: case SDLK_z: callkey("ok"); break;
      case SDLK_ESCAPE: case SDLK_BACKSPACE: case SDLK_x: callkey("back"); break;
      case SDLK_q: if (e.key.keysym.mod & KMOD_CTRL) { quitf = 1; quit_dev = 1; } break; }
  }
  else if (e.type == SDL_KEYUP) { int k = e.key.keysym.sym; if ((k == SDLK_LEFT && held == 1) || (k == SDLK_RIGHT && held == 2) || (k == SDLK_UP && held == 3) || (k == SDLK_DOWN && held == 4)) held = 0; }
  else if (e.type == SDL_JOYHATMOTION) { if (e.jhat.value & SDL_HAT_LEFT) { callkey("left"); setheld(1); } else if (e.jhat.value & SDL_HAT_RIGHT) { callkey("right"); setheld(2); } else if (e.jhat.value & SDL_HAT_UP) { callkey("up"); setheld(3); } else if (e.jhat.value & SDL_HAT_DOWN) { callkey("down"); setheld(4); } else held = 0; }
  else if (e.type == SDL_JOYAXISMOTION) joyaxis(e.jaxis.axis, e.jaxis.value);
  else if (e.type == SDL_JOYBUTTONUP) { if (e.jbutton.button < 32) jb[e.jbutton.button] = 0; }
  else if (e.type == SDL_JOYBUTTONDOWN) { if (e.jbutton.button < 32) jb[e.jbutton.button] = 1; { int b = e.jbutton.button; if (b >= 6 && b <= 9) { JSValue g = JS_GetGlobalObject(ctx); JSValue f = JS_GetPropertyStr(ctx, g, "__padWake"); if (JS_IsFunction(ctx, f)) { JSValue r = JS_Call(ctx, f, g, 0, NULL); if (JS_IsException(r)) dump_err(ctx); JS_FreeValue(ctx, r); jobs(); } JS_FreeValue(ctx, f); JS_FreeValue(ctx, g); return; } /* スタート・セレクトは、ゲームの操作には 使わない。 無線切れの案内を 消すためだけ JSへ 知らせる */ callkey((swapab ? (b == 0 || b == 2) : (b == 1 || b == 3)) ? "back" : "ok"); } }
}

/* 1周が 1秒以上 かかったとき、どの段で かかったかと、計算していたのか・待っていたのかを 1行 残す(「記録を取る」がオンのとき・起動中を除く) */
static double lap_t0 = 0, lap_in = 0, lap_js = 0, lap_draw = 0, lap_gpu = 0, lap_pres = 0; static struct rusage lap_ru;
static void lap_check(void){
  double nw = nowms(), d = lap_t0 ? nw - lap_t0 : 0;
  if (d >= 1000 && g_diag && !strstr(g_scene, "起動")) {
    struct rusage u; getrusage(RUSAGE_THREAD, &u);
    double cpu = (u.ru_utime.tv_sec - lap_ru.ru_utime.tv_sec + u.ru_stime.tv_sec - lap_ru.ru_stime.tv_sec) * 1000.0 + (u.ru_utime.tv_usec - lap_ru.ru_utime.tv_usec + u.ru_stime.tv_usec - lap_ru.ru_stime.tv_usec) / 1000.0;
    char m[240]; snprintf(m, sizeof m, "入力%.0f 進行%.0f 続き%.0f 描画%.0f 渡す%.0f 出す%.0f 計算%.0f 読み%ld", lap_in, lap_js, lap_job, lap_draw, lap_gpu, lap_pres, cpu, u.ru_majflt - lap_ru.ru_majflt); bgm_log("lap", d, m); nw = nowms(); }
  lap_t0 = nw; lap_in = lap_js = lap_job = lap_draw = lap_gpu = lap_pres = 0; if (g_diag) getrusage(RUSAGE_THREAD, &lap_ru); }
static double stall_ms = 0; /* これより長く止まった(JSの処理・絵を描く)ときは、~/mjdata/stall.log に、何をしていたかを書く(MJ_STALL=ミリ秒で変更。0で書かない) */
static void stall_log(const char *kind, double ms){
  if (stall_ms <= 0 || ms < stall_ms) return; char cx[400] = "?";
  JSValue g = JS_GetGlobalObject(ctx), f = JS_GetPropertyStr(ctx, g, "__ctx"); if (JS_IsFunction(ctx, f)) { JSValue r = JS_Call(ctx, f, g, 0, NULL); const char *s = JS_ToCString(ctx, r); if (s) { snprintf(cx, sizeof cx, "%s", s); JS_FreeCString(ctx, s); } JS_FreeValue(ctx, r); } JS_FreeValue(ctx, f); JS_FreeValue(ctx, g);
  fprintf(stderr, "stall: %s %.0fms %s\n", kind, ms, cx);
  char p[1500]; snprintf(p, sizeof p, "%s/stall.log", datadir); FILE *fp = fopen(p, "a"); if (fp) { time_t t = time(NULL); struct tm *tm = localtime(&t); fprintf(fp, "%02d:%02d:%02d %s %.0fms %s\n", tm->tm_hour, tm->tm_min, tm->tm_sec, kind, ms, cx); fclose(fp); }
}
static void bgm_log(const char *what, double ms, const char *path){ /* 記録: 専用機では、あとで不具合を調べられるよう「大事な出来事」だけを mjdata/events.log に(1日に数行。 64KBを こえたら 古い方を .old に)。 開発のとき MJ_LOG=1 なら、ぜんぶ stall.log に */
  int dev = getenv("MJ_LOG") != NULL;
  int key = !strcmp(what, "health") || !strcmp(what, "audio-reopen") || !strcmp(what, "bgm-stream-fail") || !strcmp(what, "bgm-stopped") || !strcmp(what, "boot-stuck") || !strcmp(what, "tex-fail") || !strcmp(what, "js-error") || !strcmp(what, "disp-warn") || !strcmp(what, "sys-warn") || !strcmp(what, "hang"); /* 故障の記録だけ(ふだんも取る・まれ) */
  if (!key && g_diag && (!strcmp(what, "mem-free") || !strcmp(what, "bgm-probe") || !strcmp(what, "bgm-armed") || !strcmp(what, "audio-gap") || !strcmp(what, "psi-stall") || !strcmp(what, "start") || !strcmp(what, "scene") || !strncmp(what, "video-", 6) || !strcmp(what, "slow-draw") || !strcmp(what, "lap"))) key = 1; /* 調査用は ~/mjdata/diag があるときだけ */
  static time_t boot_tt = 0; static double boot_up = 0; static int start_done = 0;
  if (!strcmp(what, "start") && !dev) { boot_tt = time(NULL); { FILE *uf = fopen("/proc/uptime", "r"); if (uf) { if (fscanf(uf, "%lf", &boot_up) < 1) boot_up = 0; fclose(uf); } } return; } /* 起動の時刻だけ おぼえておく */
  if (!dev && !key) return;
  char p[1500]; snprintf(p, sizeof p, "%s/%s", datadir, dev ? "stall.log" : "events.log");
  if (!dev) { struct stat sb; if (stat(p, &sb) == 0 && sb.st_size > 65536) { char q[1520]; snprintf(q, sizeof q, "%s.old", p); rename(p, q); } }
  FILE *fp = fopen(p, "a");
  if (fp && !dev && g_diag && boot_tt && !start_done) { start_done = 1; struct tm *bt = localtime(&boot_tt); fprintf(fp, "%02d/%02d %02d:%02d:%02d up%.0fs start 0ms \n", bt ? bt->tm_mon + 1 : 0, bt ? bt->tm_mday : 0, bt ? bt->tm_hour : 0, bt ? bt->tm_min : 0, bt ? bt->tm_sec : 0, boot_up); } /* この起動の はじめての記録: 起動の区切りを 先に 1行 */
  if (fp) { double up = 0; FILE *uf = fopen("/proc/uptime", "r"); if (uf) { if (fscanf(uf, "%lf", &up) < 1) up = 0; fclose(uf); } time_t tt = time(NULL); struct tm *tm = localtime(&tt); fprintf(fp, "%02d/%02d %02d:%02d:%02d up%.0fs %s %.0fms %s%s%s\n", tm ? tm->tm_mon + 1 : 0, tm ? tm->tm_mday : 0, tm ? tm->tm_hour : 0, tm ? tm->tm_min : 0, tm ? tm->tm_sec : 0, up, what, ms, path ? path : "", (g_diag && g_scene[0]) ? " | " : "", (g_diag && g_scene[0]) ? g_scene : ""); fclose(fp); }
  if (dev) fprintf(stderr, "%s %.0fms %s\n", what, ms, path ? path : ""); }
/* ---- 「中では動いているのに 画面だけ変わらない」の調査: 表示まわりの失敗を 記録に残す(SDLの警告・ドライバーが stderr に出す行・本体(カーネル)の行) ---- */
static void warn_log(const char *kind, const char *msg){ /* 直近8件と 同じ文は 書かない。 10分で30件まで(あとで起きる止まりも 残るように、数は 10分ごとに 戻す) */
  static char last[8][220]; static int li = 0, n = 0; static double ws = 0; double nw = nowms(); if (nw - ws > 600000) { ws = nw; n = 0; memset(last, 0, sizeof last); }
  char b[220]; snprintf(b, sizeof b, "%.200s", msg); for (char *q = b; *q; q++) if (*q == '\n' || *q == '\r' || *q == '|') *q = ' ';
  for (int i = 0; i < 8; i++) if (!strcmp(b, last[i])) return; if (n >= 30) return; n++; strcpy(last[li], b); li = (li + 1) % 8; bgm_log(kind, 0, b); }
static void sdl_log_cb(void *u, int cat, SDL_LogPriority pr, const char *m){ (void)u; fprintf(stderr, "SDL(%d): %s\n", cat, m); if (pr >= SDL_LOG_PRIORITY_WARN) warn_log("disp-warn", m); }
static int err_rd = -1, err_orig = -1, kmsg_fd = -1, errcap_on = 0;
static int warn_word(const char *s){ static const char *w[] = { "vc4", "v3d", "[drm", "drm:", "kmsdrm", "gbm", "egl", "cma", "flip", "expect corruption", "draw call", "out of memory", "oom-kill", "failed to alloc" };
  char l[300]; int i; for (i = 0; s[i] && i < 299; i++) l[i] = (char)tolower((unsigned char)s[i]); l[i] = 0; for (i = 0; i < (int)(sizeof w / sizeof w[0]); i++) if (strstr(l, w[i])) return 1; return 0; }
static void errcap_init(void){ /* 専用機(MJ_KIOSK)のときだけ: stderr を パイプに受けて、あとで main の周回で読む(詰まっても止まらないように 非ブロック) */
  if (!getenv("MJ_KIOSK") && !getenv("MJ_ERRCAP")) return; errcap_on = 1;
  int p[2]; if (pipe(p) == 0) { err_orig = dup(2); fcntl(p[0], F_SETFL, O_NONBLOCK); fcntl(p[1], F_SETFL, O_NONBLOCK); if (dup2(p[1], 2) >= 0) err_rd = p[0]; else close(p[0]); close(p[1]); }
  kmsg_fd = open("/dev/kmsg", O_RDONLY | O_NONBLOCK); if (kmsg_fd >= 0) lseek(kmsg_fd, 0, SEEK_END); else warn_log("sys-warn", "本体の記録(kmsg)は 読めない"); }
static void errcap_poll(void){
  if (!errcap_on) return; static double last = 0; double nw = nowms(); if (nw - last < 200) return; last = nw;
  if (err_rd >= 0) { char b[4096]; ssize_t n; for (int k = 0; k < 4 && (n = read(err_rd, b, sizeof b - 1)) > 0; k++) { b[n] = 0; if (err_orig >= 0) (void)!write(err_orig, b, n); for (char *q = strtok(b, "\n"); q; q = strtok(NULL, "\n")) if (strncmp(q, "SDL(", 4) && strncmp(q, "disp-warn", 9) && strncmp(q, "sys-warn", 8) && warn_word(q)) warn_log("disp-warn", q); } }
  if (kmsg_fd >= 0) { char b[1024]; for (int k = 0; k < 50; k++) { ssize_t n = read(kmsg_fd, b, sizeof b - 1); if (n < 0 && errno == EPIPE) continue; if (n <= 0) break; b[n] = 0; char *m = strchr(b, ';'); if (!m) continue; char *e = strchr(m + 1, '\n'); if (e) *e = 0; if (warn_word(m + 1)) warn_log("sys-warn", m + 1); } }
}
/* ---- 本体が止まったときの見はり: 1周が 3秒以上 回ってこなければ、そのとき どこで止まっているかを events.log に残す(「記録を取る」がオンのとき)。
   記録するだけで、ゲームは 止めない・起動し直さない(持ち主の決定: 待てば戻る止まりを、壊さないため)。 20秒 止まったままなら もう1回 記録する。 起動の間は 別の見はり(pre_watch_thread)がある ---- */
static void *wd_bt[24]; static volatile int wd_btn = 0; static pthread_t wd_main; static pid_t wd_tid = 0;
static void wd_sig(int sig){ (void)sig; int e = errno; wd_btn = backtrace(wd_bt, 24); errno = e; }
static void wd_where(char *o, size_t cap){ /* 本体のスレッドが いま どの部品の中に いるか(上から 8つ)。 合図に 答えないときは 本体(カーネル)の中で待っている */
  o[0] = 0; wd_btn = 0; pthread_kill(wd_main, SIGUSR1); for (int i = 0; i < 50 && !wd_btn; i++) SDL_Delay(10);
  char p[80], w[64] = "?", st = '?'; snprintf(p, sizeof p, "/proc/self/task/%d/wchan", (int)wd_tid); FILE *f = fopen(p, "r"); if (f) { if (fscanf(f, "%63s", w) < 1) strcpy(w, "?"); fclose(f); }
  snprintf(p, sizeof p, "/proc/self/task/%d/stat", (int)wd_tid); f = fopen(p, "r"); if (f) { char l[300]; if (fgets(l, sizeof l, f)) { char *q = strrchr(l, ')'); if (q && q[1]) st = q[2]; } fclose(f); }
  snprintf(o, cap, "状態%c 待ち=%s%s", st, w, wd_btn ? "" : " 合図に答えない"); int k = 0; /* 記録の画面で 読めるように、2つごとに 行を分ける(改行) */
  for (int i = 2; i < wd_btn && k < 8; i++) { Dl_info d; char one[90]; if (!dladdr(wd_bt[i], &d) || !d.dli_fname) continue; if (k % 2 == 0) strncat(o, "\n", cap - strlen(o) - 1); const char *b = strrchr(d.dli_fname, '/'); b = b ? b + 1 : d.dli_fname;
    if (d.dli_sname) snprintf(one, sizeof one, " < %.24s:%.40s", b, d.dli_sname); else snprintf(one, sizeof one, " < %.24s+%lx", b, (unsigned long)((char *)wd_bt[i] - (char *)d.dli_fbase)); strncat(o, one, cap - strlen(o) - 1); k++; } }
static int wd_thread(void *u){ (void)u; double seen = 0; int lv = 0; while (wd_on) { SDL_Delay(500); double b = wd_beat, d = nowms() - b; if (!wd_on || g_pre_on || d < (g_diag ? 3000 : 20000)) continue; /* 20秒以上の止まりは 故障なので、「記録を取る」が オフでも 1回 残す */
    int l = d >= 20000 ? 2 : 1; if (seen == b && lv >= l) continue; seen = b; lv = l; /* 1回の止まりで、3秒と 20秒の 2回まで */
    char w[700], m[1000]; wd_where(w, sizeof w); if (!wd_on || wd_beat != b) continue; /* 調べている間に 動き出した */
    char lt[120]; snprintf(lt, sizeof lt, "%s", wd_last); for (char *q = lt; *q; q++) if (*q == '\n' || *q == '|') *q = ' ';
    char mi[160]; mi[0] = 0; { FILE *f = fopen("/proc/meminfo", "r"); if (f) { char ln[120]; while (fgets(ln, sizeof ln, f)) { char k[40]; long kb; if (sscanf(ln, "%39[^:]: %ld", k, &kb) == 2 && (!strcmp(k, "MemFree") || !strcmp(k, "MemAvailable") || !strcmp(k, "SwapFree") || !strcmp(k, "CmaFree"))) { char o[40]; snprintf(o, sizeof o, " %s=%ldMB", k, kb / 1024); strncat(mi, o, sizeof mi - strlen(mi) - 1); } } fclose(f); } }
    snprintf(m, sizeof m, "%s%s中 さいご: %s\nメモリ%s\n%s", l == 2 ? "まだ止まっている: " : "", wd_ph, lt, mi, w);
    for (char *sv = NULL, *q = strtok_r(m, "\n", &sv); q; q = strtok_r(NULL, "\n", &sv)) bgm_log("hang", d, q); { char p[1500]; snprintf(p, sizeof p, "%s/events.log", datadir); int fd = open(p, O_WRONLY); if (fd >= 0) { fsync(fd); close(fd); } } /* 電源を切られても 残るように、すぐ SDカードへ */ } return 0; }
static void wd_start(void){ wd_main = pthread_self(); wd_tid = (pid_t)syscall(SYS_gettid); void *t[2]; backtrace(t, 2); /* 部品を 先に読んでおく(合図の中で はじめて使うと あぶない) */
  struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_handler = wd_sig; sa.sa_flags = SA_RESTART; sigaction(SIGUSR1, &sa, NULL); wd_beat = nowms(); wd_on = 1; SDL_Thread *th = SDL_CreateThread(wd_thread, "hangwatch", NULL); if (th) SDL_DetachThread(th); }
static void crash_h(int sig){ /* 落ちたとき、原因を ~/mjdata/crash.log に書く */
  char p[1500]; snprintf(p, sizeof p, "%s/crash.log", crash_dir ? crash_dir : "/tmp");
  int fd = open(p, O_WRONLY | O_CREAT | O_APPEND, 0644); if (fd >= 0) { char m[64]; int n = snprintf(m, sizeof m, "signal %d\n", sig); (void)!write(fd, m, n); void *bt[40]; int c = backtrace(bt, 40); backtrace_symbols_fd(bt, c, fd); close(fd); }
  signal(sig, SIG_DFL); raise(sig); }
const char *crash_dir = NULL;
/* mj <ルート> --say <ファイル>: 声を1つだけ鳴らして終わる(kiosk.sh が、ゲームが終わったあとに「コンセントを抜いてもイイよ」を言うため)。 最初の0.7秒は無音で、テレビの音の出口を起こす */
/* --wait <印のファイル> をつけると: 音の用意を先に すませて待ち、印ができたあと、画面の絵が 切りかわった時に鳴らす(文字と声を 同時に出すため)。 絵が見られなければ 3秒で鳴らす */
static int fb_row(unsigned char *b, int cap){ /* 画面の 上から58%の1行(「抜いてもいいよ」の文字の高さ)を読む。 読めなければ 0 */
  const char *dev = getenv("MJ_FB"), *geo = getenv("MJ_FBGEO"); int st = 0, h = 0, w = 0; /* MJ_FB・MJ_FBGEO は試験用 */
  if (geo) sscanf(geo, "%d,%d", &st, &h);
  else { FILE *f = fopen("/sys/class/graphics/fb0/stride", "r"); if (f) { if (fscanf(f, "%d", &st) != 1) st = 0; fclose(f); } f = fopen("/sys/class/graphics/fb0/virtual_size", "r"); if (f) { if (fscanf(f, "%d,%d", &w, &h) != 2) h = 0; fclose(f); } }
  if (st <= 0 || h <= 0) return 0; int fd = open(dev ? dev : "/dev/fb0", O_RDONLY); if (fd < 0) return 0;
  int n = (int)pread(fd, b, st < cap ? st : cap, (off_t)st * (h * 58 / 100)); close(fd); return n > 0 ? n : 0; }
static void say_wait(const char *go){
  static unsigned char a[16384], b[16384]; double t0 = nowms(); while (access(go, F_OK) != 0) { if (nowms() - t0 > 20000) return; SDL_Delay(10); }
  int n = fb_row(a, sizeof a); t0 = nowms();
  while (nowms() - t0 < 3000) { int m = fb_row(b, sizeof b), lit = 0, dif = 0; for (int i = 0; i < m; i++) { lit += b[i] > 8; dif += i >= n || abs(b[i] - a[i]) > 40; } if (m && lit > m / 3 && dif > m / 100) return; SDL_Delay(20); } }
static int say_file(const char *rel, const char *go){
  char full[1500]; snprintf(full, sizeof full, "%s/%s", root, rel);
  Mix_Init(MIX_INIT_MP3); if (SDL_Init(SDL_INIT_AUDIO) < 0 || !audio_open_dev()) { fprintf(stderr, "say: 音を開けません\n"); return 1; }
  Mix_Chunk *c = Mix_LoadWAV(full); if (!c) { fprintf(stderr, "say: 開けません %s\n", full); return 1; }
  SDL_Delay(700); if (go) say_wait(go); Mix_PlayChannel(-1, c, 0); while (Mix_Playing(-1)) SDL_Delay(50);
  SDL_Delay(300); Mix_CloseAudio(); SDL_Quit(); return 0;
}
int main(int argc, char **argv){
  mallopt(M_ARENA_MAX, 2); /* スレッドごとの メモリの置き場を 2つまでに(既定では CPUの数だけ 増えて、空きが ばらばらに 残る) */
  const char *shots = NULL, *vplay = NULL; int auto_ = 0, maxframes = 0; char *files[64]; int nf = 0;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--shots") && i + 1 < argc) shots = argv[++i];
    else if (!strcmp(argv[i], "--vplay") && i + 1 < argc) vplay = argv[++i];
    else if (!strcmp(argv[i], "--auto")) auto_ = 1;
    else if (!strcmp(argv[i], "--vtest") && i + 1 < argc) return vid_test(argv[i + 1]);
    else if (!strcmp(argv[i], "--frames") && i + 1 < argc) maxframes = atoi(argv[++i]);
    else if (i == 1) strncpy(root, argv[i], sizeof root - 1);
  }
  for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--say")) return say_file(argv[i + 1], i + 3 < argc && !strcmp(argv[i + 2], "--wait") ? argv[i + 3] : NULL);
  boot_status(); { SDL_Thread *bt = SDL_CreateThread(boot_status_thread, "bootst", NULL); if (bt) SDL_DetachThread(bt); } /* 起動したことを、すぐ OLED に知らせ、JS が引きつぐまで 0.5秒ごとに 書きつづける(重い読みこみで 止まっても OLED が 寝ないように) */
  { const char *sv = getenv("MJ_STALL"); if (sv) stall_ms = atof(sv); }
  const char *fp = getenv("MJ_FONT"); if (!fp) fp = findfont(); if (!fp) { fprintf(stderr, "日本語フォントがありません: sudo apt install fonts-ipafont-gothic\n"); return 1; }
  strncpy(fontpath, fp, sizeof fontpath - 1);
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_EVENTS) < 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
  SDL_ShowCursor(SDL_DISABLE); /* マウスの矢印は、画面を開く前に消しておく(開いたあとに消すと、起動の時に一瞬 見える) */
  IMG_Init(IMG_INIT_WEBP | IMG_INIT_PNG); TTF_Init();
  int windowed = getenv("MJ_WINDOWED") != NULL, ww = 1080, wh = 642; if (windowed && sscanf(getenv("MJ_WINDOWED"), "%dx%d", &ww, &wh) != 2) { ww = 1080; wh = 642; } /* MJ_WINDOWED=832x468 など、窓の大きさも指定できる */
  win = SDL_CreateWindow("シンプル操作 AI本格麻雀", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, windowed ? ww : 0, windowed ? wh : 0, windowed ? SDL_WINDOW_RESIZABLE : SDL_WINDOW_FULLSCREEN_DESKTOP);
  if (!win) { fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
  ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE);
  if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
  if (!ren) { fprintf(stderr, "renderer: %s\n", SDL_GetError()); return 1; }
  SDL_RenderSetLogicalSize(ren, W, H); SDL_ShowCursor(SDL_DISABLE);
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1"); loading_screen(0, 1); /* 起動の絵を すぐ出す(音の準備を待つ間、下の画面が見えて ちらついていたので、音は このあと) */
  if (!getenv("MJ_NOSOUND")) { if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0 && audio_open_dev()) { int mf = Mix_Init(MIX_INIT_MP3); audio_ok = 1; int fr, nc; Uint16 fm; Mix_QuerySpec(&fr, &fm, &nc); printf("audio: ok (driver=%s, %dHz, ch=%d, mp3=%s)\n", SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?", fr, nc, (mf & MIX_INIT_MP3) ? "ok" : "NG"); } else fprintf(stderr, "audio? %s\n", SDL_GetError()); }
  { /* ゲーム本体(JS・絵)の優先度を、少し下げる: 重い処理で止まっても、BGMの音(別スレッド)が、先に動けるように。 MJ_NICE=0 で、やめる */
    int nv = getenv("MJ_NICE") ? atoi(getenv("MJ_NICE")) : 6; if (nv > 0) setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), nv); }
  SDL_RendererInfo ri; SDL_GetRendererInfo(ren, &ri); printf("renderer: %s\n", ri.name);
  for (int i = 0; i < SDL_NumJoysticks(); i++) { SDL_JoystickOpen(i); }
  initdata(); crash_dir = datadir; { char dfp[1500]; snprintf(dfp, sizeof dfp, "%s/diag", datadir); g_diag = (access(dfp, F_OK) == 0) || getenv("MJ_LOG") != NULL; } bgm_log("start", 0, ""); errcap_init(); SDL_LogSetOutputFunction(sdl_log_cb, NULL); SDL_LogSetAllPriority(SDL_LOG_PRIORITY_WARN); /* 記録(MJ_LOG=1 のとき)に 起動の印を 入れる(log_summary.sh が いちばん あたらしい起動から あとだけ 見せるため) */ signal(SIGSEGV, crash_h); signal(SIGABRT, crash_h); signal(SIGBUS, crash_h); signal(SIGILL, crash_h); signal(SIGFPE, crash_h); preload(); { char wp[1500]; snprintf(wp, sizeof wp, "%s/native/app/warm.mp4", root); vid_warm_start(wp); }
  rt = JS_NewRuntime(); JS_SetMemoryLimit(rt, 192 * 1024 * 1024); JS_SetMaxStackSize(rt, 2 * 1024 * 1024); JS_SetHostPromiseRejectionTracker(rt, rejected, NULL);
  ctx = JS_NewContext(rt); JSValue g = JS_GetGlobalObject(ctx);
  JSValue gfx = JS_NewObject(ctx);
  reg(gfx, "dry", j_dry, 1); reg(gfx, "rrect", j_rrect, 9); reg(gfx, "fill", j_fill, 8); reg(gfx, "frame", j_frame, 8); reg(gfx, "image", j_image, 6); reg(gfx, "imageTop", j_imagetop, 5); reg(gfx, "fillTop", j_filltop, 8); reg(gfx, "imageRotTop", j_imagerottop, 7); reg(gfx, "textTop", j_texttop, 8); reg(gfx, "imageSil", j_imagesil, 6); reg(gfx, "text", j_text, 8); reg(gfx, "imageRot", j_imagerot, 7); reg(gfx, "textRot", j_textrot, 8); reg(gfx, "measure", j_measure, 2);
  reg(gfx, "health", j_health, 0); reg(gfx, "unload", j_unload, 1); reg(gfx, "ls", j_ls, 2); reg(gfx, "warm", j_warm, 2); reg(gfx, "bootWatch", j_bootwatch, 1); reg(gfx, "free", j_free, 1); reg(gfx, "clear", j_clear, 3); reg(gfx, "present", j_present, 0); reg(gfx, "keyLat", j_keylat, 0); reg(gfx, "view", j_view, 2); reg(gfx, "clip", j_clip, 4); reg(gfx, "layerBegin", j_layerbegin, 1); reg(gfx, "layerEnd", j_layerend, 0); reg(gfx, "layer", j_layer, 1); reg(gfx, "status", j_status, 1); reg(gfx, "mem", j_mem, 0); reg(gfx, "fails", j_fails, 0); reg(gfx, "preload", j_preload, 1); reg(gfx, "grab", j_grab, 1); reg(gfx, "shot", j_shot, 1); JS_SetPropertyStr(ctx, gfx, "bold", JS_TRUE); /* 太字(字の大きさをマイナスで指定)に対応している、という印。古い本体(再ビルド前)では、JSが太字を使わないようにする */ reg(gfx, "snap", j_snap, 1);
  JS_SetPropertyStr(ctx, g, "gfx", gfx);
  JSValue snd = JS_NewObject(ctx); reg(snd, "play", j_play, 2); reg(snd, "playAt", j_playat, 3); reg(snd, "cancelAt", j_cancelat, 0); reg(snd, "drop", j_drop, 1); reg(snd, "len", j_len, 1); reg(snd, "stopAll", j_stopall, 0); reg(snd, "pauseAll", j_pause, 0); reg(snd, "resumeAll", j_resume, 0); reg(snd, "music", j_music, 2); reg(snd, "musicVol", j_mvol, 1); reg(snd, "musicInfo", j_musicinfo, 0);
  JS_SetPropertyStr(ctx, g, "snd", snd); reg(g, "__readtext", j_readtext, 1); reg(g, "__diag", j_diag, 1); reg(g, "__logclear", j_logclear, 0); reg(g, "__evlog", j_evlog, 3); reg(g, "__evscene", j_evscene, 1); reg(g, "__readdir", j_readdir, 1); reg(g, "__vopen", j_vopen, 2); reg(g, "__vsharp", j_vsharp, 1); reg(g, "__vstate", j_vstate, 0); reg(g, "__vseek", j_vseek, 1); reg(g, "__vpause", j_vpause, 1); reg(g, "__vclose", j_vclose, 0); JS_SetPropertyStr(ctx, g, "__dataDir", JS_NewString(ctx, datadir));
  { /* 動画の置き場所: ~/mjdata/video、SDカードのbootの mjdata(Windowsからも見えるところ)。それぞれ、直下も探す */
    static const char *bases[] = { "/boot/firmware/mjdata", "/boot/mjdata", NULL }; JSValue arr = JS_NewArray(ctx); int k = 0; char b[1400];
    snprintf(b, sizeof b, "%s/video", datadir); JS_SetPropertyUint32(ctx, arr, k++, JS_NewString(ctx, b)); JS_SetPropertyUint32(ctx, arr, k++, JS_NewString(ctx, datadir));
    snprintf(b, sizeof b, "%s/video", root); JS_SetPropertyUint32(ctx, arr, k++, JS_NewString(ctx, b)); /* git で取得する動画(リポジトリの mahjong/video)。 同じ名前が mjdata/video にあれば、そちらを先に使う */
    for (int i = 0; bases[i]; i++) { snprintf(b, sizeof b, "%s/video", bases[i]); JS_SetPropertyUint32(ctx, arr, k++, JS_NewString(ctx, b)); JS_SetPropertyUint32(ctx, arr, k++, JS_NewString(ctx, bases[i])); }
    JS_SetPropertyStr(ctx, g, "__videoDirs", arr); }
  rnd_seed(); { JSValue mo = JS_GetPropertyStr(ctx, g, "Math"); reg(mo, "random", j_random, 0); JS_FreeValue(ctx, mo); }
  { /* 電源を入れるたびに変わる印。 「1日○回まで」を、日付でなく これで数える(時計がないため)。 MJ_BOOTID は試験用 */
    char id[64] = ""; const char *e = getenv("MJ_BOOTID"); if (e) snprintf(id, sizeof id, "%s", e); else { FILE *f = fopen("/proc/sys/kernel/random/boot_id", "r"); if (f) { if (!fgets(id, sizeof id, f)) id[0] = 0; fclose(f); } }
    id[strcspn(id, "\n")] = 0; if (id[0]) JS_SetPropertyStr(ctx, g, "__boot", JS_NewString(ctx, id)); }
  reg(g, "print", j_print, 1); reg(g, "__now", j_now, 0); reg(g, "__quit", j_quit, 0); reg(g, "__load", j_load, 1); reg(g, "__save", j_save, 2); reg(g, "__swapab", j_swapab, 1); reg(g, "__shanten", j_shanten, 2); reg(g, "__slotlist", j_slotlist, 0); reg(g, "__slotload", j_slotload, 1); reg(g, "__slotsave", j_slotsave, 2); reg(g, "__slotdel", j_slotdel, 1);
  { if (getenv("MJ_FPS")) JS_SetPropertyStr(ctx, g, "__perfEnv", JS_NewBool(ctx, 1)); if (getenv("MJ_DEV")) JS_SetPropertyStr(ctx, g, "__devCmds", JS_NewBool(ctx, 1)); } /* MJ_DEV=1 のときだけ 隠しコマンド(試験用)が 使える */
  { const char *tp = getenv("MJ_TEACHER"); if (tp) JS_SetPropertyStr(ctx, g, "__teacherEnv", JS_NewString(ctx, tp)); }
  { const char *cp = getenv("MJ_CPU"); if (cp) JS_SetPropertyStr(ctx, g, "__cpuEnv", JS_NewString(ctx, cp)); }
  { const char *sy = getenv("MJ_STYLE"); if (sy) JS_SetPropertyStr(ctx, g, "__styleEnv", JS_NewString(ctx, sy)); } /* MJ_STYLE=old で、前のバージョン(浮世絵版の前)の絵に戻す */
  { const char *cl = getenv("MJ_CALL"); if (cl) JS_SetPropertyStr(ctx, g, "__callEnv", JS_NewString(ctx, cl)); } /* MJ_CALL=old で、ポン・チー・ロンの宣言を、前の見た目に戻す */
  { const char *lo = getenv("MJ_LEARN"); if (lo) JS_SetPropertyStr(ctx, g, "__learnEnv", JS_NewString(ctx, lo)); } /* MJ_LEARN=old で、点数計算の勉強を、前の(タブの)見た目に戻す */
  { const char *yo = getenv("MJ_YOU"); if (yo) JS_SetPropertyStr(ctx, g, "__youEnv", JS_NewString(ctx, yo)); } /* MJ_YOU=old で、前の「あなた」の絵に戻す */
  JS_SetPropertyStr(ctx, g, "__auto", JS_NewBool(ctx, auto_)); if (shots) JS_SetPropertyStr(ctx, g, "__shotDir", JS_NewString(ctx, shots));
  const char *list[] = { "native/app/prelude.js", "js/tiles.js", "js/rules.js", "js/forms.js", "js/chars.js", "js/ai.js", "js/coach.js", "js/game.js", "js/banter.js", "js/banter2.js", "js/banter3.js", "js/banter4.js", "js/banter5.js", "js/chars2.js", "js/rank.js", "native/app/icon.js", "js/ruby.js", "js/drill.js", "native/app/stats.js", "native/app/learn.js", "native/app/dictdata.js", "native/app/dicepat.js", "native/app/map2data.js", "native/app/nsnd.js", "native/app/nui.js", NULL };
  for (int i = 0; list[i]; i++) { char p[1500]; snprintf(p, sizeof p, "%s/%s", root, list[i]); if (evalfile(p)) return 3; }
  { const char *sc = getenv("MJ_SCRIPT"); if (sc) { char p[1500]; snprintf(p, sizeof p, "%s", sc); evalfile(p); } } /* 試験用: 追加のJSを読む */
  SDL_PumpEvents(); SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT); held = 0; axisdir[0] = axisdir[1] = 0; for (int i = 0; i < 32; i++) jb[i] = 0; key_block_until = nowms() + 450; /* 起動中に押されたボタンは、なかったことに */
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
  tgt = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, W, H);
  if (!tgt) { fprintf(stderr, "target: %s\n", SDL_GetError()); return 1; }
  if (vplay) { /* 動画だけの動作テスト(窓は出るが、ゲームは動かさない) */
    if (!vid_open(vplay, 0)) { printf("open NG\n"); return 1; }
    double t0 = nowms(); int shown = 0, seeked = 0; extern void vid_dbg(double);
    while (nowms() - t0 < 8000) { SDL_Event ee; while (SDL_PollEvent(&ee)); static int it = 0; it++; if (vid_update()) shown++; SDL_Delay(2);
      if (!seeked && nowms() - t0 > 4000) { seeked = 1; j_vseek(ctx, JS_UNDEFINED, 1, (JSValue[]){ JS_NewFloat64(ctx, 120) }); printf("seek -> 120\n"); }
      if (((int)(nowms() - t0)) % 1000 < 3) { JSValue st = j_vstate(ctx, JS_UNDEFINED, 0, NULL); JSValue p = JS_GetPropertyUint32(ctx, st, 0); double pos; JS_ToFloat64(ctx, &pos, p); printf("t=%.1f pos=%.2f shown=%d drop=%d under=%d\n", (nowms() - t0) / 1000, pos, shown, V.dropped, V.under); SDL_Delay(5); } }
    vid_close(); return 0; }
  int frames = 0, shotn = 0, keep = 0; double perf_t0 = nowms(), perf_draw = 0, perf_pres = 0, perf_logic = 0, perf_logicmax = 0; int perf_n = 0, perf_p = 0; int perf = getenv("MJ_PERF") != NULL;
  JSValue gg = JS_GetGlobalObject(ctx);
  wd_start();
  while (!quitf) {
    lap_check(); wd_beat = nowms(); wd_ph = "入力"; health_read(); if (h_level >= 1) { static double lt = 0; double need = (h_level >= 2 ? 150 : 40) - (nowms() - lt); if (need > 0 && need < 200) SDL_Delay((Uint32)need); lt = nowms(); } /* 熱いときは、描く回数を減らして、本体を休ませる */
    audio_watch(); mem_watch(); errcap_poll(); if (getenv("MJ_TEST_WARN")) { static int tw = 0; if (!tw && nowms() > 6000) { tw = 1; fprintf(stderr, "vc4: (test) Draw call returned Cannot allocate memory.  Expect corruption.\n"); SDL_LogError(SDL_LOG_CATEGORY_VIDEO, "(test) Could not queue pageflip: -16"); } } { static double ag = 0; double tn = nowms(); if (tn - ag > 1000) { ag = tn; if (audio_ok) audio_gap_log(); } }
    static double it0 = 0, it_ms = 0; { double tn0 = nowms(); if (it0) it_ms = it_ms * 0.7 + (tn0 - it0) * 0.3; it0 = tn0; } /* 1周にかかった時間(長押しの速さを、描く速さに合わせる) */
    SDL_Event e; int got = SDL_WaitEventTimeout(&e, (keep || vid_active()) ? 1 : 8);
    while (got) { handle_event(&e); got = SDL_PollEvent(&e); }
    { int both = (jb[8] && jb[9]) || (jb[6] && jb[7]); if (both) { if (!menu_t0) menu_t0 = nowms(); else if (menu_t0 > 0 && nowms() - menu_t0 > 1200) { callkey("menu"); menu_t0 = -1; } } else menu_t0 = 0; } /* スタート+セレクトを長押し: メニュー(終了など) */
    if (held && nowms() >= held_next) { callkey(HELD[held]); held_next = nowms() + (it_ms * 1.1 > 95 ? (it_ms * 1.1 > 220 ? 220 : it_ms * 1.1) : 95); }
    if (vid_update() && keep < 1) keep = 1; /* 動画の新しい絵が来たら、画面に出す */
    wd_ph = "進行"; double tl0 = nowms(); lap_in = tl0 - lap_t0; int need = callframe(); { double d = nowms() - tl0; lap_js = d; perf_logic += d; if (d > perf_logicmax) perf_logicmax = d; stall_log("logic", d); }
    if (need) {
      wd_ph = "描画"; double t0 = nowms(); if (SDL_SetRenderTarget(ren, tgt) != 0) warn_log("disp-warn", SDL_GetError()); ntop = 0;
      JSValue f = JS_GetPropertyStr(ctx, gg, "__draw"); JSValue r = JS_Call(ctx, f, gg, 0, NULL); if (JS_IsException(r)) dump_err(ctx); JS_FreeValue(ctx, r); JS_FreeValue(ctx, f); jobs(); lap_draw = nowms() - t0;
      if (shots && frames % 10 == 0 && shotn < 40) { char p[1600]; snprintf(p, sizeof p, "%s/s%02d.bmp", shots, shotn++); SDL_Surface *su = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888); SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888, su->pixels, su->pitch); SDL_SaveBMP(su, p); SDL_FreeSurface(su); }
      { double g0 = nowms(); SDL_SetRenderTarget(ren, NULL); lap_gpu = nowms() - g0; } keep = 3; perf_draw += nowms() - t0; perf_n++; stall_log("draw", nowms() - t0);
    }
    if (keep > 0) { wd_ph = "画面に出す"; double t0 = nowms(); SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); /* 画面を消す色を 黒に決める(前は 最後に使った色: 画面の右・下はしの 1ドットに 黄色などが 見えた) */ SDL_RenderClear(ren); SDL_RenderCopy(ren, tgt, NULL, NULL); vid_render(); for (int i = 0; i < ntop; i++) { if (topq[i].kind == 1) { SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND); SDL_SetRenderDrawColor(ren, topq[i].r, topq[i].g, topq[i].b, topq[i].a); SDL_RenderFillRect(ren, &topq[i].d); } else if (topq[i].kind == 0) { SDL_SetTextureAlphaMod(topq[i].tx, topq[i].a); SDL_RenderCopyEx(ren, topq[i].tx, &topq[i].sr, &topq[i].d, topq[i].ang, NULL, SDL_FLIP_NONE); SDL_SetTextureAlphaMod(topq[i].tx, 255); } else { SDL_SetTextureAlphaMod(topq[i].tx, 255); SDL_RenderCopy(ren, topq[i].tx, &topq[i].sr, &topq[i].d); } } { static double st0 = 0; static int dn[16]; if (!st0) st0 = nowms(); const char *sp = getenv("MJ_SNAP"), *sl = getenv("MJ_SNAPS"); if (sp && sl) { char b[256]; strncpy(b, sl, 255); b[255] = 0; int ti = 0; for (char *t = strtok(b, ","); t && ti < 16; t = strtok(NULL, ","), ti++) if (!dn[ti] && nowms() - st0 >= atoi(t)) { dn[ti] = 1; char fn[1600]; snprintf(fn, sizeof fn, "%s_%s.bmp", sp, t); int ow, oh; SDL_GetRendererOutputSize(ren, &ow, &oh); SDL_Surface *su = SDL_CreateRGBSurfaceWithFormat(0, ow, oh, 32, SDL_PIXELFORMAT_ARGB8888); SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888, su->pixels, su->pitch); SDL_SaveBMP(su, fn); SDL_FreeSurface(su); } } } if (snappath[0]) { int ow, oh; SDL_GetRendererOutputSize(ren, &ow, &oh); SDL_Surface *su = SDL_CreateRGBSurfaceWithFormat(0, ow, oh, 32, SDL_PIXELFORMAT_ARGB8888); SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888, su->pixels, su->pitch); SDL_SaveBMP(su, snappath); SDL_FreeSurface(su); snappath[0] = 0; } { SDL_ClearError(); double pt = nowms(); SDL_RenderPresent(ren); double pd = nowms() - pt; const char *pe = SDL_GetError(); if (*pe) { char w[220]; snprintf(w, sizeof w, "画面に出せない: %.160s", pe); warn_log("disp-warn", w); } if (pd > 1000) { char w[80]; snprintf(w, sizeof w, "画面に出すのに %.0fms", pd); warn_log("disp-warn", w); } } keep--; lap_pres = nowms() - t0; perf_pres += lap_pres; perf_p++; if (key_t0) { double l = nowms() - key_t0; kl_sum += l; kl_n++; if (l > kl_max) kl_max = l; key_t0 = 0; } }
    { static double bgm_chk = 0; double tn = nowms(); if (tn - bgm_chk > 500) { bgm_chk = tn; /* BGMが、止めていないのに止まっていたら、もう一度鳴らして記録する(原因を調べるため) */
        if (audio_ok && mu_bgm && SDL_TryLockMutex(mu_bgm) == 0) { /* 曲を切りかえている最中は、何もしない(待たない) */
        if (audio_ok && bgm_want == 2 && bgms_failed()) { bgm_log("bgm-stream-fail", 0, bgm_path); bgms_close(); { char fp[1500]; snprintf(fp, sizeof fp, "%s/%s", root, bgm_path); bgm = Mix_LoadMUS(fp); if (bgm) { Mix_PlayMusic(bgm, bgm_loop ? -1 : 1); bgm_want = 1; } else bgm_want = 0; } } /* 先読み再生で開けなかったときは、ふつうの再生にもどる */
        if (audio_ok && bgm_want == 1 && bgm && !Mix_PlayingMusic()) { bgm_restarts++; bgm_log("bgm-stopped", 0, bgm_path); Mix_PlayMusic(bgm, bgm_loop ? -1 : 1); }
        SDL_UnlockMutex(mu_bgm); } } }
    frames++; if (maxframes && frames >= maxframes) break;
    if (perf && nowms() - perf_t0 > 3000) { printf("fonts=%d\n", nfonts); printf("perf: 描く %.1fms(%d回) / 画面に出す %.1fms(%d回)\n", perf_n ? perf_draw / perf_n : 0, perf_n, perf_p ? perf_pres / perf_p : 0, perf_p); { long rss = 0; FILE *sf = fopen("/proc/self/statm", "r"); if (sf) { long a; if (fscanf(sf, "%ld %ld", &a, &rss) < 2) rss = 0; fclose(sf); } JSMemoryUsage mu; JS_ComputeMemoryUsage(rt, &mu); printf("perf2: 思考・進行 合計%.0fms 最大%.0fms / JS %ldMB / 全体 %ldMB / 絵%d 文字%d\n", perf_logic, perf_logicmax, (long)(mu.malloc_size / 1048576), rss * 4 / 1024, nimg, ntxt); } fflush(stdout); perf_t0 = nowms(); perf_draw = perf_pres = perf_logic = perf_logicmax = 0; perf_n = perf_p = 0; }
  }
  wd_on = 0; save_wait(); save2_wait(); /* 書きかけのセーブがあれば、終わるのを待つ */
  { /* 終わったことを、OLED(mjoled)に知らせる。 まず「保存中(まだ抜かないで)」、 SDカードへの書きこみ(sync)が終わってから「抜いてよい」。 自動起動(kiosk.sh)のときは、そのあとの書きこみ禁止(boot の remount)まで 済んでから kiosk.sh が「抜いてよい」を出す */
    const char *fp = getenv("MJ_OLED_FILE") ? getenv("MJ_OLED_FILE") : "/dev/shm/mj_oled.txt";
    { FILE *f = fopen(fp, "w"); if (f) { fprintf(f, quit_dev ? "scene=MAINT\npose=think\nmsg=MAINTENANCE\n" : "scene=SAVING\npose=think\nmsg=SAVING\n"); fclose(f); } }
    bgms_close(); Mix_HookMusic(NULL, NULL); Mix_CloseAudio(); SDL_Quit(); /* 画面・音を 先に ぜんぶ 閉じる(これに 数秒 かかる: 閉じおわるまでは「終了中」のまま) */
    if (!quit_dev) { sync(); if (!getenv("MJ_KIOSK")) { FILE *f = fopen(fp, "w"); if (f) { fprintf(f, "scene=EXIT\npose=calm\nmsg=UNPLUG OK\n"); fclose(f); } } } }
  return quit_dev ? 10 : 0;
}
