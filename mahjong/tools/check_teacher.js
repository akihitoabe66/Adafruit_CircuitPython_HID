/* 麻雀先生の「★の牌」と「解説の文」が 食い違っていないかを、自動の対局で まとめて調べる。
   使い方: node tools/check_teacher.js [秒数=50] [種=1] [打つ人=先生どおり]   打つ人: 先生どおり / 鳴き好き / 高い手 / 早い手 / 染め手 / 七対子 / 守り / 攻め / でたらめ / ときどき守らない(3回に1回は ★ではない牌を切る)     食い違いが 0件なら 終了コード 0 */
const fs = require('fs'), path = require('path'), vm = require('vm');
const R = path.join(__dirname, '..'), secs = +(process.argv[2] || 50), seed0 = +(process.argv[3] || 1);
globalThis.window = globalThis; const LS = {}; globalThis.localStorage = { getItem: (k) => (k in LS ? LS[k] : null), setItem(k, v) { LS[k] = String(v); }, removeItem(k) { delete LS[k]; } };
for (const f of ['tiles', 'rules', 'chars', 'ai', 'game', 'coach']) vm.runInThisContext(fs.readFileSync(path.join(R, 'js', f + '.js'), 'utf8'), { filename: f });
MJ.icon = MJ.icon || (() => ''); MJ.cpuSpeed = MJ.cpuSpeed || (() => 'fast');
// 画面側(nui.js)の「上の案内の文」と「カード」を作る部分を、そのまま取り出して使う
const nui = fs.readFileSync(path.join(R, 'native/app/nui.js'), 'utf8');
const cutFn = (name) => { const i = nui.indexOf('  function ' + name + '('); const j = nui.indexOf('\n  }', i); if (i < 0 || j < 0) throw new Error(name + ' が nui.js に ありません'); return nui.slice(i, j + 4); };
const cutLine = (h) => { const i = nui.indexOf(h); if (i < 0) throw new Error(h); return nui.slice(i, nui.indexOf('\n', i)); };
const N = vm.runInThisContext('(function(){' + cutLine('  const tagCls = ') + '\n' + cutLine('  const htmlText = ') + '\n' + cutFn('teacherAdvice') + '\n' + cutFn('parseCards') + '\nreturn {teacherAdvice, parseCards};})()');
/* 解説を見てもらう側の 打ち方。[鳴き, ダマ, リーチ, 攻め, 高い手, 染め手, 七対子] の好みの強さ。 助言は いつも同じ先生が行い、実際に切る牌・鳴きは この人が決める */
const WHO = process.argv[4] || '先生どおり', PERSONA = { 先生どおり: null, 鳴き好き: [1, 0.2, 0.2, 0.3, 0, 0.1, 0], 高い手: [0.05, 0.1, 1, 0.5, 1, 0.3, 0.2], 早い手: [0.8, 0, 0.6, 0.2, 0, 0, 0], 染め手: [0.6, 0.3, 0.3, 0.3, 0.8, 1, 0], 七対子: [0, 0.4, 0.4, 0, 0.5, 0, 1], 守り: [0.1, 0.8, 0.1, -1, 0.2, 0, 0.1], 攻め: [0.4, 0, 1, 1, 0.6, 0.2, 0], ときどき守らない: null, でたらめ: [1, 0, 0.5, 1, 0, 0, 0] }, PV = PERSONA[WHO];
if (PV === undefined) throw new Error('打つ人の名前が ちがいます: ' + WHO);
let sd = seed0 * 104729 + 7; Math.random = () => { sd = (sd + 0x6D2B79F5) >>> 0; let t = sd; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
const A = MJ.AI, bad = {}, ex = {}, cnt = {}; let seen = 0, calls = 0, turns = 0, openN = 0, called = 0, sims = 0, after = null;
const hit = (k, o) => { bad[k] = (bad[k] || 0) + 1; (ex[k] = ex[k] || []).length < 2 && ex[k].push(o); };
const FIGHT = /勝負しましょう|前に出|押しましょう|作り直|手を進めましょう|目指しましょう|手を残しましょう|リーチのチャンス|リーチをかけて役をつけるのが基本|狙いましょう/;
// 「鳴いてOK」と言われたとおりに 鳴いたとしたら、次に先生は 何と言うか(その場で 作ってみて、元に戻す)
const simCall = (g, q, op, b) => {
  const t = op.tile.t, pon = b.kind === 'ポン', ch = pon ? null : op.chi[b.idx || 0], need = pon ? [t, t] : ch.use, hand = q.hand, kk = q.kuikae, dr = q.drawn, use = [], ld = g.lastDiscard && g.lastDiscard.d, was = ld && ld.called;
  q.hand = hand.slice(); for (const u of need) use.push(q.hand.splice(q.hand.findIndex((x) => x.t === u), 1)[0]);
  q.melds.push({ kind: pon ? 'pon' : 'chi', t: Math.min(t, ...need), tiles: use.concat([op.tile]), from: op.from === undefined ? 1 : op.from, called: op.tile }); q.kuikae = ch ? ch.forbid || [] : [t]; q.drawn = null; if (ld) ld.called = true;
  try { sims++; after = { text: b.text, sh: MJ.shanten(MJ.toCounts(q.hand), q.melds.length) }; look(g, q, { tsumo: null, riichi: [], ankan: [], kakan: [], afterCall: true, forbid: q.kuikae }); }
  finally { q.melds.pop(); q.hand = hand; q.kuikae = kk; q.drawn = dr; if (ld) ld.called = was; after = null; }
};
const mark = (g, q, a) => { if (a.act === 'pon' || a.act === 'chi') called++; };
function look(g, p, opts) {
  const h = N.teacherAdvice(g, p, opts); if (!h || h.tsumo) return h;
  const an = A.analyze(g, p, { know: 2, deep: true, deepN: 6, budget: 200 }), riichi = an.opps.length > 0;
  const a = MJ.Coach.selfAdvice(g, p, opts, { pickT: h.t, riichiRec: h.riichi, kan: h.kan || null }), cards = N.parseCards(a.html), all = cards.map((c) => '【' + c.title + '】' + c.text).join('\n');
  const e = an.evals.find((x) => x.t === h.t); if (!e) return h; const dn = (x) => (x.danger ? x.danger.score : 0), min = Math.min(...an.evals.map(dn)), live = g.live.length, back = e.sh > an.minSh, c1 = an.c.slice(); c1[e.t]--; const nx = e.sh <= 1 ? A.ukeireOf(c1, an.f, e.sh, an.vis).n : 0; // nx: 切ったあとに 手が進む牌の枚数
  const o = { hand: p.hand.map((x) => MJ.tileName(x.t)).join(' '), 山: live, ['★']: MJ.tileName(h.t) + (e.danger ? '(' + e.danger.tag + ')' : ''), 手: an.minSh + '→' + e.sh, 有効牌: nx || e.ukeire.n, 構え: h.label, 上の文: h.say, カード: all };
  const T = (re) => cards.find((c) => re.test(c.title));
  if (h.riichi === false && /リーチのチャンス|リーチをかけて役をつけるのが基本|リーチする牌を選んで/.test(all)) hit('リーチしないのに リーチをすすめる文', o);
  turns++; if (p.melds.length) openN++;
  const ya = T(/目指す役/); if (p.melds.some((m) => m.from >= 0) && ya && /(^|\n)・(リーチ|平和|ピンフ|七対子|一盃口|二盃口|メンゼンツモ)[:：]/.test(ya.text)) hit('鳴いているのに 門前だけの役を 目指す役にあげる', o);
  if (p.melds.some((m) => m.from >= 0) && (T(/リーチのチャンス/) || h.riichi)) hit('鳴いているのに リーチの話をする', o);
  if (after) { const f = after; after = null; o.直前の鳴き = f.text; if (h.label === 'オリる') hit('鳴きをすすめた直後に「オリる」', o); if (/役がない|役がつかない/.test(all + h.say)) hit('役があると言って鳴かせた直後に「役がない」', o); if (e.sh > f.sh) hit('鳴きをすすめたのに 手が戻る', o); }
  { const rec = T(/おすすめの捨て牌/); for (const y of ['対々和', '三色', '一気通貫', '混一色', '清一色', '一盃口', '平和', 'タンヤオ']) if (rec && new RegExp(y + '[^。\\n]*狙').test(rec.text) && !(ya && ya.text.includes(y))) hit('★の理由の役(' + y + ')が 目指す役にない', o); }
  if (!riichi) { const top = A.byEff(an.evals)[0];
    if (back && !h.broke) hit('リーチもないのに ★で手が戻る', o);
    if (!back && e.sh === an.minSh && e.sh > 0 && top && e.ukeire.n < top.ukeire.n * 0.7 && !/有効牌は\d+枚多い/.test(all)) hit('★の有効牌が 7割より少ないのに、理由の説明がない', Object.assign(o, { 最多: MJ.tileName(top.t) + ' ' + top.ukeire.n })); }
  if (!riichi) return h; seen++; cnt[h.label] = (cnt[h.label] || 0) + 1;
  const st = A.advisePush(g, p, an);
  if (st.label !== h.label || (st.label === 'オリる') !== !!T(/オリます/) || (st.label !== 'オリる' && !(T(/構え/) || { title: '' }).title.includes(st.label))) hit('上の文と 解説で 構えが ちがう', o);
  if (/半押し/.test(all)) hit('「半押し」と「回し打ち」の 言葉が まざる', o);
  if (h.label === 'オリる') {
    if (FIGHT.test(all) || T(/目指す役|リーチのチャンス|おすすめの捨て牌/)) hit('オリるのに 戦う内容がある', o);
    if (/0シャンテン<|0シャンテンで遠|回しましょう/.test(all + h.say)) hit('オリる理由の文が おかしい', o);
    if (dn(e) > min + 1.5) hit('オリるのに ★が 安全な牌ではない', o);
    const Q = A.quietOf(g, p), qd = (t) => Q.reduce((s, w) => s + w.pr * A.quietDanger(g, an, w, t).score, 0), my = qd(e.t), alt = an.evals.find((x) => dn(x) <= dn(e) && qd(x.t) < my - 1);
    if (alt) hit('リーチした人に同じだけ安全で、ほかの人には もっと安全な牌が あるのに 選んでいない', Object.assign(o, { もっと安全: MJ.tileName(alt.t) }));
    if (Q.some((w) => w.calls && w.pr >= 0.3) && !/鳴いている.*は\?/.test(all)) hit('鳴いている人が いるのに、その人への危険の説明がない', o);
    if (/鳴いている人にも 安全です/.test(h.say) && Q.some((w) => w.calls && w.pr >= 0.3 && A.quietDanger(g, an, w, e.t).score > 0)) hit('安全ではないのに「鳴いている人にも安全」', o);
  } else {
    if (/オリましょう|オリます/.test(all + h.say)) hit('オリないのに オリの文がある', o);
    if (back && !(e.sh <= 1 && live >= 20 && nx >= 8)) hit('手を壊すのに「' + h.label + '」', o);
    const w = T(/どうして/), top = A.byEff(an.evals)[0];
    if (w && e !== top && (back || top.ukeire.n > e.ukeire.n) && !(e.danger && new RegExp('ロンされ|安全|危な|現物').test(w.text))) hit('安全で選んだのに「どうして?」が 手の進みの話だけ', o);
    if (an.minSh >= 1 && live <= 8 && h.label === '回し打ち' && A.rankInfo(g, p).rank !== 4) hit('間に合わないのに「回し打ち」', o);
    if (h.label === '押す' && back && !h.broke) hit('押すのに 手が戻る', o);
  }
  return h;
}
const tr0 = A.traits; A.traits = (p) => { if (!(PV && p.char && p.char.mine)) return tr0(p); return { call: PV[0], dama: PV[1], rii: PV[2], atk: PV[3], val: PV[4], color: PV[5], pair: PV[6] }; };
(async () => {
  const t0 = Date.now(); let i = 0;
  while (Date.now() - t0 < secs * 1000) {
    i++; const g = new MJ.Game({ fast: true, allCpu: true, cpuLevel: 2 + (i % 4), chars: [MJ.CHARS[1 + i % 5], MJ.CHARS[7 + i % 5], MJ.CHARS[13 + i % 5]], length: 'east' });
    g.players.forEach((q) => { q.isHuman = false; }); const me = g.players[0]; me.coachType = 'balance'; me.char = Object.assign({}, me.char, { style: 'balanced', level: 4, ai: 4 }); me.style = Object.assign({}, me.char, { style: PV && PV[3] >= 0.5 ? 'attack' : PV && PV[3] <= -0.5 ? 'defense' : 'balanced', mine: true }); after = null;
    const cs = A.coachSelf; A.coachSelf = function (gg, p, opts, ty, op) {
      if (p !== me || opts.tsumo) return cs.call(this, gg, p, opts, ty, op);
      let h; try { h = look(gg, p, opts); } catch (e) { hit('エラー ' + e.message, { st: String(e.stack).slice(0, 400) }); }
      if (PV) { const ch = me.char; me.coachType = null; me.char = me.style; try { if (WHO === 'でたらめ' && !p.riichi && Math.random() < 0.35 && p.melds.length === (p.melds0 || 0)) return { act: 'discard', tile: p.drawn || p.hand[(Math.random() * p.hand.length) | 0] }; return A.chooseSelf(gg, p, opts); } finally { me.coachType = 'balance'; me.char = ch; } }
      if (WHO === 'ときどき守らない' && !p.riichi && Math.random() < 0.33) { const fb = opts.forbid || [], c = p.hand.filter((x) => !fb.includes(x.t)); return { act: 'discard', tile: c[(Math.random() * c.length) | 0] }; }
      if (!h || !h.t && h.t !== 0 || h.t < 0) return cs.call(this, gg, p, opts, ty, op); const tile = p.hand.find((x) => x.t === h.t); return { act: h.riichi ? 'riichi' : 'discard', tile };
    };
    const cr = A.chooseReact; A.chooseReact = function (gg, q, op) { let bb = null; // ポン・チーの 助言: ひとことと 解説が 合っているか
      if (q === me && !me.riichi && !op.ron && (op.pon || (op.chi && op.chi.length))) try {
        const b = MJ.Coach.reactBrief(gg, q, op), html = MJ.Coach.reactAdvice(gg, q, op), cs2 = N.parseCards(html), all = cs2.map((c) => '【' + c.title + '】' + c.text).join('\n'), ri = gg.players.some((x) => x !== q && x.riichi);
        if (b) { bb = b; calls++; const o = { ひとこと: JSON.stringify(b).slice(0, 500), リーチ: ri, カード: all }; if (process.env.RAW && calls <= 6) console.log(o);
          if (b.rec === 'call' ? !all.includes(b.text) : /してOK/.test(all)) hit('鳴きの ひとことと 解説が ちがう', o);
          if (b.rec === 'call') simCall(gg, q, op, b); }
      } catch (e) { hit('鳴きエラー ' + e.message, { st: String(e.stack).slice(0, 300) }); }
      if (q !== me || !PV) { const a = cr.call(this, gg, q, op); if (q === me) mark(gg, q, a, bb); return a; }
      const ch = me.char; me.coachType = null; me.char = me.style; let a; try { a = cr.call(this, gg, q, op); } finally { me.coachType = 'balance'; me.char = ch; } mark(gg, q, a, bb); return a; };
    try { await g.run(); } catch (e) { hit('対局エラー ' + e.message, { st: String(e.stack).slice(0, 300) }); } A.coachSelf = cs; A.chooseReact = cr;
  }
  console.log('【' + WHO + '】 対局 ' + i + ' / 見た手番 ' + turns + '(鳴いた手 ' + openN + ') / 鳴いた回数 ' + called + ' / すすめどおり鳴いた後を試した ' + sims + ' / リーチを受けた場面 ' + seen + ' / 鳴ける場面 ' + calls + ' / 構え ' + JSON.stringify(cnt)); console.log('食い違い ' + (Object.keys(bad).length ? JSON.stringify(bad, null, 1) : '0件'));
  if (process.env.EX) for (const k in ex) { console.log('\n■ ' + k); ex[k].slice(0, +process.env.EX).forEach((o) => console.log(typeof o === 'object' ? Object.keys(o).map((q) => q + ': ' + o[q]).join('\n') : o)); }
  process.exit(Object.keys(bad).length ? 1 : 0);
})();
