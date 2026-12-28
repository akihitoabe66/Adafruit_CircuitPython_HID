/* 練習問題: 何切る / 役づくり / 守備 / 鳴き判断 / 待ち当て / 点数計算 を毎回ランダムな問題で練習する */
(function (G) {
  const MJ = (G.MJ = G.MJ || {});
  /* クイズの相手は、もう登場している(解放された)人だけ。4人に足りないときだけ、全員から */
  const quizChars = () => { let l = MJ.CHARS.slice(); try { if (MJ.Rank && MJ.Rank.unlocked) { const u = l.filter((c) => MJ.Rank.unlocked(c.id)); if (u.length >= 4) l = u; } } catch (e) { /* ignore */ } return l; };
  const A = MJ.AI;
  const tn = MJ.tileName;
  const ic = MJ.icon;
  const rnd = (n) => Math.floor(Math.random() * n);
  const pick = (a) => a[rnd(a.length)];
  const WINDS = ['東', '南', '西', '北'];

  /* ---------- 牌プール(枚数4枚の制約を守って牌を取り出す) ---------- */
  class Pool {
    constructor() {
      this.by = Array.from({ length: 34 }, (_, t) => [0, 1, 2, 3].map((k) => ({ id: t * 4 + k, t, red: MJ.isRedId(t * 4 + k) })).sort((a, b) => (a.red ? 1 : 0) - (b.red ? 1 : 0)));
      this.used = new Set();
    }
    left(t) { return this.by[t].filter((x) => !this.used.has(x.id)).length; }
    take(t) {
      for (const x of this.by[t]) if (!this.used.has(x.id)) { this.used.add(x.id); return x; }
      return null;
    }
    takeMany(ts) {
      const out = [];
      for (const t of ts) { const x = this.take(t); if (!x) return null; out.push(x); }
      return out;
    }
  }
  const sortTiles = (a) => a.sort((x, y) => x.t - y.t || x.id - y.id);

  /* 面子の種類 */
  const shun = (s, r) => [s * 9 + r, s * 9 + r + 1, s * 9 + r + 2];
  const koutsu = (t) => [t, t, t];
  function randSet(suits, honorP) {
    if (Math.random() < honorP) return koutsu(27 + rnd(7));
    const s = pick(suits);
    if (Math.random() < 0.72) return shun(s, rnd(7));
    return koutsu(s * 9 + rnd(9));
  }
  /* 4面子1雀頭 (型だけ) */
  function randomComplete(opts = {}) {
    const suits = opts.suits || MJ.shuffle([0, 1, 2]).slice(0, 1 + rnd(2));
    const sets = [];
    for (let i = 0; i < 4; i++) sets.push(randSet(suits, opts.honorP == null ? 0.1 : opts.honorP));
    const pair = Math.random() < (opts.honorPair == null ? 0.2 : opts.honorPair) ? 27 + rnd(7) : pick(suits) * 9 + rnd(9);
    return { sets, pair, suits };
  }
  const flat = (c) => [].concat(...c.sets, [c.pair, c.pair]);

  /* 完成形から n 枚を別の牌にすり替えた手牌(型崩れさせて向聴数を上げる) */
  function makeHand(pool, o = {}) {
    for (let tries = 0; tries < 200; tries++) {
      const c = randomComplete(o);
      const types = flat(c);
      const cnt = new Array(34).fill(0);
      for (const t of types) cnt[t]++;
      if (cnt.some((n) => n > 4)) continue;
      let ts = types.slice();
      const rep = o.replace == null ? 2 : o.replace;
      for (let i = 0; i < rep; i++) {
        const k = rnd(ts.length);
        const nt = Math.random() < 0.6 ? pick(c.suits) * 9 + rnd(9) : Math.random() < 0.5 ? 27 + rnd(7) : rnd(27);
        ts[k] = nt;
      }
      const n = o.tiles || 14;
      while (ts.length > n) ts.splice(rnd(ts.length), 1);
      const c3 = new Array(34).fill(0);
      ts.forEach((t) => c3[t]++);
      if (c3.some((n) => n > 3)) continue;
      if (n === 14 && MJ.shanten(c3, 0) < 0) continue; // すでに和了(アガリ)の形は出さない(「どれを切る?」にならない)
      const p2 = new Pool();
      p2.used = new Set(pool.used);
      const tiles = p2.takeMany(ts);
      if (!tiles) continue;
      pool.used = p2.used;
      return sortTiles(tiles);
    }
    return null;
  }

  /* ---------- 局面(CPUの河など)を持つ仮のゲーム ---------- */
  function mock(o) {
    const dealer = o.dealer || 0;
    const chars = o.chars || [];
    const players = [0, 1, 2, 3].map((s) => ({
      seat: s, name: s === 0 ? 'あなた' : (chars[s] ? chars[s].short : 'CPU'), char: chars[s] || { id: 0, level: 3 }, isHuman: s === 0,
      hand: s === 0 ? o.hand : [], melds: s === 0 ? o.melds || [] : [], discards: [], discardTypes: new Set(),
      riichi: false, riichiSeq: -1, kuikae: [], score: 25000, ippatsu: false,
    }));
    const log = [];
    let seq = 0;
    const rivers = o.rivers || [[], [], [], []];
    const max = Math.max(0, ...rivers.map((r) => r.length));
    for (let i = 0; i < max; i++) {
      for (const s of [1, 2, 3, 0]) {
        const tile = rivers[s][i];
        if (!tile) continue;
        seq++;
        const isR = o.riichiIdx && o.riichiIdx[s] === i;
        players[s].discards.push({ tile, riichi: !!isR, called: false, seq });
        players[s].discardTypes.add(tile.t);
        log.push({ seq, tile, by: s });
        if (isR) { players[s].riichi = true; players[s].riichiSeq = seq; }
      }
    }
    return {
      players, doraInd: o.doraInd || [], doraAll: o.doraInd || [], discardLog: log, seq, dealer, roundWind: 0, mode: 'drill',
      seatWindOf(p) { return (p.seat - dealer + 4) % 4; }, menzen(p) { return p.melds.every((m) => m.kind === 'ankan'); },
      live: new Array(40), handCount: 0, kyoku: 0, honba: 0,
    };
  }
  const randTile = (pool, numP = 0.72) => {
    for (let i = 0; i < 30; i++) {
      const t = Math.random() < numP ? rnd(27) : 27 + rnd(7);
      const x = pool.take(t);
      if (x) return x;
    }
    return null;
  };
  function randRiver(pool, n) {
    const r = [];
    for (let i = 0; i < n; i++) { const x = randTile(pool); if (x) r.push(x); }
    return r;
  }
  const iconsOf = (arr, max = 12) => arr.slice(0, max).map(ic).join('');
  const typesIcons = (ts) => ts.map(ic).join('');

  /* 場の説明 */
  const sitHTML = (g, extra) => `<span class="chip dealer">東一局</span> あなたは<b>${WINDS[g.seatWindOf(g.players[0])]}家</b>${g.dealer === 0 ? '(親)' : '(子)'}　ドラ表示牌 ${g.doraInd.map((d) => ic(d.t)).join('')}${extra ? '　' + extra : ''}`;

  /* ====================================================================
     1) 何切る (牌効率)
     ==================================================================== */
  /* 問題づくりを、短く区切る: 条件に合う手ができるまで 何度も作り直すので、ラズパイでは 1秒以上 止まることがある。
     Drill.until に 時刻を入れておくと、それを過ぎたら { more } を返す(more() で 続きから)。 入れなければ 今までどおり 1回で最後まで作る */
  const late = () => MJ.Drill.until > 0 && Date.now() >= MJ.Drill.until;
  function genEff(from) {
    for (let tries = from || 0; tries < 400; tries++) {
      if (late()) return { more: () => genEff(tries) };
      const pool = new Pool();
      const dora = randTile(pool, 1);
      const hand = makeHand(pool, { replace: 1 + rnd(3), honorP: 0.12 });
      if (!hand) continue;
      const rivers = [0, 1, 2, 3].map(() => randRiver(pool, 3 + rnd(4)));
      const g = mock({ hand, doraInd: [dora], rivers, chars: MJ.shuffle(quizChars()).slice(0, 4) });
      const an = A.analyze(g, g.players[0], { know: 2 });
      if (an.minSh < 1 || an.minSh > 2 || an.evals.length < 6) continue;
      const rank = A.byEff(an.evals);
      const best = MJ.Coach.teacherPick(g, g.players[0], an, rank[0]); // 同じ枚数の時の 選び方は、麻雀先生と そろえる
      if (MJ.Coach.toitoiPick(g, g.players[0], an, rank[0])) continue; // 有効牌の枚数で 答えを決める問題なので、役を優先する手(対子と刻子の手)は 出さない
      const second = rank.find((e) => A.effScore(e) < A.effScore(best) - 0.01);
      if (!second || A.effScore(best) - A.effScore(second) < 4) continue;
      return {
        cat: 'eff', kind: 'tile', title: '何を切る?(牌効率)', hand, g, an, rank, best,
        sit: sitHTML(g, `<b>${an.minSh}シャンテン</b>の形`), prompt: '14枚の手牌から、<b>1枚切る</b>なら何を切りますか?(目標: テンパイに近づく牌を残す)',
        grade(tile) {
          const e = an.evals.find((x) => x.t === tile.t);
          const ok = e.sh === best.sh && e.ukeire.n >= best.ukeire.n - 1;
          const near = !ok && e.sh === best.sh;
          const top = [best].concat(rank.filter((x) => x !== best)).slice(0, 4).map((x) => `<li>${x === best ? '★' : ''}${ic(x.t)} ${tn(x.t)} → ${x.sh === an.minSh ? `有効牌 <b>${x.ukeire.n}枚</b>` : `シャンテンが戻る(${x.sh}シャンテン)`}${x.t === tile.t ? ' ←あなたの選択' : ''}</li>`).join('');
          const why = MJ.Coach.reasonFor(g, g.players[0], an, best);
          return {
            r: ok ? 'ok' : near ? 'near' : 'ng',
            html: `<p>おすすめは <b>${ic(best.t)} ${tn(best.t)}</b>。${why}。${MJ.Coach.valueNote(g, g.players[0], an, best)}</p><ul class="cc-ul">${top}</ul><div class="cc-s">有効牌=引くとシャンテン数が進む牌の残り枚数。同じシャンテンなら<b>有効牌が多い</b>方を選びます。孤立した字牌・端牌→ターツ(形)の弱い方、の順に切るのが基本です。</div>`,
          };
        },
      };
    }
    return null;
  }

  /* ====================================================================
     2) 守備 (安全牌を選ぶ)
     ==================================================================== */
  const THEMES = {
    genbutsu: { name: '現物', tag: (t) => t === '現物' },
    suji: { name: 'スジ', tag: (t) => t === 'スジ' || t === 'スジ・カベ' },
    nakasuji: { name: '中スジ(4・5・6)', tag: (t, k) => t === 'スジ' && k < 27 && k % 9 >= 3 && k % 9 <= 5 },
    kabe: { name: 'カベ', tag: (t) => t === 'カベ' || t === 'スジ・カベ' },
    honor: { name: '字牌の見え枚数', tag: (t) => /字牌/.test(t) || t === '全見え' },
    mix: { name: '総合', tag: () => true },
  };
  function genDef(theme, from) {
    theme = theme || pick(['genbutsu', 'suji', 'nakasuji', 'kabe', 'honor', 'mix']);
    for (let tries = from || 0; tries < 600; tries++) {
      if (late()) return { more: () => genDef(theme, tries) };
      const pool = new Pool();
      const rs = 1 + rnd(3);
      const others = [1, 2, 3].filter((s) => s !== rs);
      const dora = randTile(pool, 1);
      const hand = makeHand(pool, { replace: 3 + rnd(2), honorP: 0.08 });
      if (!hand) continue;
      const rivers = [[], [], [], []];
      const types = new Set(hand.map((h) => h.t));
      const L = 9 + rnd(6);
      const need = []; // 河に入れたい牌
      let ok = true;
      const addRiver = (seat, t) => { const x = pool.take(t); if (!x) { ok = false; return; } rivers[seat].push(x); };
      const r1 = Math.random() < 0.5;
      if (theme === 'genbutsu') {
        const cand = [...types].filter((t) => t < 27 && t % 9 >= 2 && t % 9 <= 6);
        if (!cand.length) continue;
        addRiver(rs, pick(cand));
      } else if (theme === 'suji') {
        const cand = [...types].filter((t) => t < 27 && (t % 9 <= 2 || t % 9 >= 6));
        if (!cand.length) continue;
        const t = pick(cand);
        addRiver(rs, t % 9 <= 2 ? t + 3 : t - 3);
      } else if (theme === 'nakasuji') {
        const cand = [...types].filter((t) => t < 27 && t % 9 >= 3 && t % 9 <= 5);
        if (!cand.length) continue;
        const t = pick(cand);
        addRiver(rs, t - 3); addRiver(rs, t + 3);
      } else if (theme === 'kabe') {
        const cand = [...types].filter((t) => t < 27 && t % 9 >= 1 && t % 9 <= 7);
        if (!cand.length) continue;
        const t = pick(cand);
        const K = Math.random() < 0.5 ? t + 1 : t - 1;
        if (K < 0 || Math.floor(K / 9) !== Math.floor(t / 9)) continue;
        if (types.has(K)) continue;
        for (let i = 0; i < 4; i++) addRiver(i % 2 ? others[0] : others[1], K);
      } else if (theme === 'honor') {
        const hs = [...types].filter((t) => t >= 27);
        if (!hs.length) continue;
        const h = pick(hs);
        for (let i = 0; i < 2; i++) addRiver(pick(others), h);
      }
      if (!ok) continue;
      for (let s = 1; s <= 3; s++) {
        const extra = (s === rs ? L : L - rnd(2)) - rivers[s].length;
        for (let i = 0; i < extra; i++) {
          const x = randTile(pool, 0.75);
          if (!x) continue;
          // 手牌と同じ種類は河に入れすぎない(テーマが壊れるため)
          if (types.has(x.t) && theme !== 'mix' && Math.random() < 0.9) { pool.used.delete(x.id); continue; }
          rivers[s].push(x);
        }
        MJ.shuffle(rivers[s]);
      }
      const g = mock({ hand, doraInd: [dora], rivers, riichiIdx: { [rs]: rivers[rs].length - 1 - rnd(2) }, chars: MJ.shuffle(quizChars()).slice(0, 4), dealer: rnd(4) });
      const an = A.analyze(g, g.players[0], { know: 2 });
      if (!an.opps.length) continue;
      const rank = A.bySafety(an.evals);
      const safest = rank[0];
      const danger = an.evals.filter((e) => e.danger.score >= 12).length;
      if (safest.danger.score > 8 || danger < 2 || an.evals.length < 6 || /^(全見え|安全)$/.test(safest.danger.tag)) continue;
      if (!THEMES[theme].tag(safest.danger.tag, safest.t)) continue;
      if (theme !== 'genbutsu' && theme !== 'mix' && an.evals.some((e) => e.danger.tag === '現物')) continue;
      const opp = g.players[rs];
      return {
        cat: 'def', kind: 'tile', theme, title: `どれを切る?(守備: ${THEMES[theme].name})`, hand, g, an, rank, rs,
        sit: sitHTML(g, ''), prompt: `${opp.name}がリーチしました。あなたは<b>オリ(守備)</b>を選びます。<b>いちばん安全な牌</b>を1枚切ってください。`,
        grade(tile) {
          const e = an.evals.find((x) => x.t === tile.t);
          const min = safest.danger.score;
          const okk = e.danger.score <= min + 1.2;
          const near = !okk && e.danger.score <= min + 5;
          const list = rank.slice(0, 4).map((x, i) => `<li>${i === 0 ? '🥇' : i === 1 ? '🥈' : i === 2 ? '🥉' : ''}${ic(x.t)} ${tn(x.t)} … <b>${x.danger.tag}</b>(危険度 約${Math.round(x.danger.score)}%)${x.t === tile.t ? ' ←あなたの選択' : ''}</li>`).join('');
          const help = MJ.Coach.TAG_HELP[safest.danger.tag] || MJ.Coach.TAG_HELP[(safest.danger.tag || '').replace(/\(.*\)/, '')] || '';
          return {
            r: okk ? 'ok' : near ? 'near' : 'ng',
            html: `<p>いちばん安全なのは <b>${ic(safest.t)} ${tn(safest.t)}</b>(${safest.danger.tag})。</p><div class="cc-s">${safest.danger.why}</div><ul class="cc-ul">${list}</ul><p>あなたが選んだ ${ic(tile.t)} は <b>${e.danger.tag}</b>(約${Math.round(e.danger.score)}%)。${e.danger.why}</p>${help ? `<div class="cc cc-help"><div class="cc-b">${help}</div></div>` : ''}`,
          };
        },
      };
    }
    return null;
  }

  /* ====================================================================
     3) 鳴き判断
     ==================================================================== */
  function genCall(goal, from) {
    const target = goal || (Math.random() < 0.5 ? 'call' : 'pass');
    for (let tries = from || 0; tries < 500; tries++) {
      if (late()) return { more: () => genCall(target, tries) };
      const pool = new Pool();
      const dora = randTile(pool, 1);
      const dealer = rnd(4);
      let hand = makeHand(pool, { replace: 1 + rnd(2), honorP: 0.15, tiles: 14 });
      if (!hand) continue;
      hand.splice(rnd(hand.length), 1); // 13枚
      sortTiles(hand);
      const g = mock({ hand, doraInd: [dora], dealer, chars: MJ.shuffle(quizChars()).slice(0, 4) });
      const me = g.players[0];
      const c = MJ.toCounts(hand);
      // 出された牌を決める(ポン/チーができる牌を優先)
      const cand = [];
      for (let t = 0; t < 34; t++) {
        if (pool.left(t) === 0) continue;
        const opts = callOptions(c, t);
        if (opts.length) cand.push({ t, opts });
      }
      if (!cand.length) continue;
      const cd = pick(cand);
      const offered = pool.take(cd.t);
      const fromName = pick(['上家(左)', '対面', '下家(右)']);
      const usable = cd.opts.filter((o) => o.kind === 'pon' || fromName === '上家(左)'); // チーは 左の人の牌だけ
      if (!usable.length) continue;
      const evs = usable.map((o) => ({ o, ev: A.callEval(g, me, o.kind, cd.t, o.use, true) }));
      const offer = (xs) => ({ pon: xs.some((o) => o.kind === 'pon'), chi: xs.filter((o) => o.kind === 'chi').map((o) => ({ use: o.use })), kan: false, ron: false, tile: offered });
      const brief = MJ.Coach.reactBrief(g, me, offer(usable)); // 正解は、対局中の 麻雀先生と 同じ判断
      if (!brief || (brief.rec === 'call' && /対々和/.test(brief.text))) continue; // 対々和へのポンは、下の説明(鳴いた時点の役)と 合わないので 出さない
      const wantCall = brief.rec === 'call';
      if (tries < 400 && wantCall !== (target === 'call')) continue; // 問題の偏りを避ける: 鳴く・見送るを 半分ずつ
      const labels = evs.map((x, i) => ({ id: 'c' + i, label: x.o.kind === 'pon' ? `ポン(${ic(cd.t)}${ic(cd.t)}+${ic(cd.t)})` : `チー(${ic(x.o.use[0])}${ic(x.o.use[1])}+${ic(cd.t)})`, x }));
      labels.push({ id: 'pass', label: '見送り(鳴かない)' });
      const chiLabels = labels.filter((l) => l.x && l.x.o.kind === 'chi');
      const best = !wantCall ? 'pass' : brief.kind === 'ポン' ? labels.find((l) => l.x && l.x.o.kind === 'pon').id : chiLabels[brief.idx].id;
      const alsoOk = new Set(labels.filter((l) => l.x && (MJ.Coach.reactBrief(g, me, offer([l.x.o])) || {}).rec === 'call').map((l) => l.id)); // ほかの鳴き方でも よいもの(おしい)
      return {
        cat: 'call', kind: 'choice', title: '鳴く?見送る?', hand, g, melds: [],
        sit: sitHTML(g, `${fromName}が ${ic(cd.t)} を捨てました`), prompt: `手牌は13枚です。<b>${tn(cd.t)}</b>を鳴きますか?`,
        options: labels.map((l) => ({ id: l.id, html: l.label })),
        grade(id) {
          const lines = evs.map((x) => `<li>${x.o.kind === 'pon' ? 'ポン' : `チー(${ic(x.o.use[0])}${ic(x.o.use[1])})`}: シャンテン ${x.ev.before}→<b>${x.ev.after}</b> / ${x.ev.yaku.ok ? `<span class="good">${x.ev.yaku.why}</span>` : `<span class="bad">${x.ev.yaku.why}</span>`}${x.ev.menzen ? ' / 門前を崩す' : ''}</li>`).join('');
          const r = id === best ? 'ok' : alsoOk.has(id) ? 'near' : 'ng';
          return { r, html: `<p>おすすめは <b>${labels.find((l) => l.id === best).label}</b>。</p><p>${brief.text}</p><ul class="cc-ul">${lines}</ul><div class="cc-s">鳴きの基本: <b>役が確実につく</b>ことと <b>手が進む</b>ことが必要(遠い手の 役牌の対子は例外)。あと1歩の 門前の手は、鳴かずに リーチを 狙うのが基本です。</div>` };
        },
      };
    }
    return null;
  }
  function callOptions(c, t) {
    const o = [];
    if (c[t] >= 2) o.push({ kind: 'pon' });
    if (t < 27) {
      const n = t % 9;
      const has = (u) => u >= 0 && Math.floor(u / 9) === Math.floor(t / 9) && c[u] > 0;
      if (n >= 2 && has(t - 2) && has(t - 1)) o.push({ kind: 'chi', use: [t - 2, t - 1] });
      if (n >= 1 && n <= 7 && has(t - 1) && has(t + 1)) o.push({ kind: 'chi', use: [t - 1, t + 1] });
      if (n <= 6 && has(t + 1) && has(t + 2)) o.push({ kind: 'chi', use: [t + 1, t + 2] });
    }
    return o;
  }

  /* ====================================================================
     4) 役づくり (狙える役)
     ==================================================================== */
  const YAKU_INFO = {
    tanyao: ['タンヤオ', '2〜8の数牌だけで作る役(1飜)。鳴いてもOKなので初心者向き。1・9・字牌を切っていけば成立します。'],
    chiitoi: ['七対子', '対子を7組そろえる役(2飜・25符)。対子が5組以上あれば狙い目。同じ牌4枚は1組にしか数えません。'],
    honitsu: ['混一色', '1つの色の数牌+字牌だけで作る役(門前3飜/鳴き2飜)。字牌のポンで進めやすい。'],
    yakuhai: ['役牌', '白・發・中(や場風・自風)の刻子で1飜。対子があれば、出たらポンで役が確定します。'],
    pinfu: ['平和(ピンフ)', '門前で、順子4つ+役のつかない雀頭+両面待ち(1飜)。字牌や刻子がない手はピンフ向き。'],
    toitoi: ['対々和', '刻子(同じ牌3枚)を4つそろえる役(2飜)。対子が多い手でポンしながら狙えます。鳴かずに4つそろえて、ツモか単騎待ちで上がると四暗刻(役満)。シャンポン待ちをロンしたときは、対々和+三暗刻(4飜)です。'],
    ittsu: ['一気通貫', '同じ色で123・456・789の順子をそろえる役(門前2飜/鳴き1飜)。'],
    sanshoku: ['三色同順', '萬子・筒子・索子で同じ数字の順子(例:234)をそろえる役(門前2飜/鳴き1飜)。'],
  };
  /* 鳴かずに 刻子が3つある手は、三暗刻が もう出来ている → その手の答えは 三暗刻(混一色などより 先)。 出題の抽選(YAKU_INFO)には 入れない */
  const SANANKOU = ['三暗刻', '鳴かずに作った刻子が3つある役(2飜)。'];
  const yakuInfo = (x) => (x === 'sanankou' ? SANANKOU : YAKU_INFO[x]);
  const YAKU_HAN = { tanyao: 1, yakuhai: 1, pinfu: 1, chiitoi: 2, toitoi: 2, ittsu: 2, sanshoku: 2, honitsu: 3 }; // 各役の飜(門前の目安): 点数の高い役を優先して答えにする
  /* その手牌(13枚)で、各役が「狙える形」かどうか(おおまかな目安)。 出題の答えが ひとつに決まるか調べるのに使う */
  function yakuViable(c) {
    const v = {}; let yao = 0, honors = 0, pairs = 0, trips = 0, dr = false; const suit = [0, 0, 0];
    for (let t = 0; t < 34; t++) { if (!c[t]) continue; if (MJ.isYaochu(t)) yao += c[t]; if (t >= 27) honors += c[t]; else suit[(t / 9) | 0] += c[t]; if (c[t] >= 2) pairs++; if (c[t] >= 3) trips++; if (t >= 31 && c[t] >= 2) dr = true; }
    v.tanyao = yao <= 3;
    v.chiitoi = pairs >= 5;
    v.honitsu = Math.max(...suit) + honors >= 11;
    v.yakuhai = dr || (honors >= 2 && [27, 28, 29, 30, 31, 32, 33].some((t) => c[t] >= 2));
    v.toitoi = trips >= 2 && pairs >= 4;
    v.pinfu = honors === 0 && trips === 0 && pairs <= 1;
    let it = false, ss = false;
    for (let s = 0; s < 3; s++) { let blocks = 0; for (let b = 0; b < 3; b++) { const x = s * 9 + b * 3; if (c[x] && c[x + 1] && c[x + 2]) blocks += 2; else if ((c[x] ? 1 : 0) + (c[x + 1] ? 1 : 0) + (c[x + 2] ? 1 : 0) >= 2) blocks += 1; } if (blocks >= 5) it = true; }
    for (let r = 0; r < 7; r++) { let n = 0; for (let s = 0; s < 3; s++) { const x = s * 9 + r; n += (c[x] ? 1 : 0) + (c[x + 1] ? 1 : 0) + (c[x + 2] ? 1 : 0) >= 2 ? 1 : 0; } if (n === 3) ss = true; }
    v.ittsu = it; v.sanshoku = ss;
    return v;
  }
  function genYaku() {
    const kinds = Object.keys(YAKU_INFO);
    for (let tries = 0; tries < 300; tries++) {
      const k = pick(kinds);
      const pool = new Pool();
      let ts = [];
      const S = MJ.shuffle([0, 1, 2]);
      const s0 = S[0], s1 = S[1];
      if (k === 'tanyao') {
        for (let i = 0; i < 4; i++) ts.push(...(Math.random() < 0.75 ? shun(pick(S), 1 + rnd(5)) : koutsu(pick(S) * 9 + 1 + rnd(7))));
        const pt = pick(S) * 9 + 1 + rnd(7); ts.push(pt, pt);
        ts.splice(rnd(ts.length), 1);
        ts.splice(rnd(ts.length), 1, Math.random() < 0.5 ? pick(S) * 9 + (Math.random() < 0.5 ? 0 : 8) : 27 + rnd(7));
      } else if (k === 'chiitoi') {
        const used = new Set();
        const np = 5 + rnd(2);
        while (used.size < np) used.add(Math.random() < 0.8 ? pick(S) * 9 + rnd(9) : 27 + rnd(7));
        used.forEach((t) => ts.push(t, t));
        while (ts.length < 13) ts.push(rnd(27));
        ts = ts.slice(0, 13);
      } else if (k === 'honitsu') {
        for (let i = 0; i < 3; i++) ts.push(...(Math.random() < 0.6 ? shun(s0, rnd(7)) : koutsu(s0 * 9 + rnd(9))));
        ts.push(...koutsu(27 + rnd(7)));
        const ph = 27 + rnd(7); ts.push(ph);
        if (Math.random() < 0.5) ts.splice(rnd(ts.length), 1, s1 * 9 + rnd(9));
      } else if (k === 'yakuhai') {
        const d = 31 + rnd(3);
        ts.push(d, d);
        for (let i = 0; i < 3; i++) ts.push(...randSet([s0, s1], 0));
        ts.push(s0 * 9 + rnd(9), s1 * 9 + rnd(9), rnd(27));
        ts = ts.slice(0, 13);
      } else if (k === 'pinfu') {
        for (let i = 0; i < 4; i++) ts.push(...shun(pick(S), rnd(7)));
        const pt = pick(S) * 9 + 1 + rnd(7); ts.push(pt, pt);
        // 両面待ちになるように、1枚抜く(順子の端)
        const idx = ts.findIndex((t, i) => i % 3 === 0 && i < 12 && t % 9 >= 1 && t % 9 <= 5);
        if (idx < 0) continue;
        ts.splice(idx, 1);
      } else if (k === 'toitoi') { // 刻子2つ+対子3つ(3つめの刻子は まだ)。 刻子3つ+対子2つだと もうテンパイ(三暗刻のシャンポン待ち)で、出題の「まだテンパイしていません」と くいちがう
        for (let i = 0; i < 2; i++) ts.push(...koutsu(Math.random() < 0.25 ? 27 + rnd(7) : pick(S) * 9 + rnd(9)));
        for (let i = 0; i < 3; i++) { const a = Math.random() < 0.25 ? 27 + rnd(7) : pick(S) * 9 + rnd(9); ts.push(a, a); }
        ts.push(rnd(27));
      } else if (k === 'ittsu') {
        const s = s0;
        ts.push(...shun(s, 0), ...shun(s, 3), s * 9 + 6, s * 9 + 7);
        ts.push(...randSet([s1], 0));
        const pt = s1 * 9 + rnd(9); ts.push(pt, pt);
        ts = ts.slice(0, 13);
      } else if (k === 'sanshoku') {
        const r = 1 + rnd(5);
        ts.push(...shun(0, r), ...shun(1, r), shun(2, r)[0], shun(2, r)[1]);
        ts.push(...randSet([0, 1, 2], 0));
        const pt = rnd(27); ts.push(pt, pt);
        ts = ts.slice(0, 13);
      }
      if (ts.length !== 13) { if (ts.length === 14) ts.splice(rnd(14), 1); else continue; }
      { // テンパイしてしまう形は、1枚を別の牌に かえて「まだテンパイしていない」形にする
        const cn = (a) => { const c = Array(34).fill(0); a.forEach((t) => c[t]++); return c; };
        for (let m = 0; m < 10 && MJ.shanten(cn(ts), 0) <= 0; m++) { const i = rnd(13), old = ts[i]; ts[i] = rnd(27); if (MJ.shanten(cn(ts), 0) <= 0) ts[i] = old; }
      }
      const hand = pool.takeMany(ts);
      if (!hand) continue;
      sortTiles(hand);
      const cnt = MJ.toCounts(hand);
      if (MJ.shanten(cnt, 0) <= 0) continue; // もうテンパイの手は、「まだテンパイしていません」と くいちがうので出さない
      const via = yakuViable(cnt);
      const trips = cnt.filter((n) => n >= 3).length, made = trips >= 3, ans = made ? 'sanankou' : k; // made: 三暗刻が もう出来ている
      if (!made && !via[k]) continue; // 答えの役が、手牌から ほんとうに狙える形か
      // 「いちばん狙いやすい役」は、点数の高い役を優先する: 手で狙えるほかの役に、答えより高い役が あれば その出題はやめる。 選択肢にも、その手で狙える役は 入れない(迷わないように)
      if (!made && Object.keys(via).some((x) => x !== k && via[x] && YAKU_HAN[x] > YAKU_HAN[k])) continue;
      // 三暗刻が出来ている手では、対々和も まちがいと言い切れないので 選択肢に入れない。 三暗刻は、刻子が1つ以下の手では まちがいの選択肢にも出る(出たら正解、と分からないように)
      const names = Object.keys(YAKU_INFO).filter((x) => x !== ans && !via[x] && !(made && x === 'toitoi')).concat(trips <= 1 ? ['sanankou'] : []);
      if (names.length < 3) continue;
      const opts = MJ.shuffle([ans].concat(MJ.shuffle(names).slice(0, 3)));
      const extra = !made ? '' : '<p>この手は、同じ牌3枚の組が もう3つあります。崩さないでください。</p>' + (via.honitsu ? '<p>色もそろえば 混一色(門前3飜)が重なり、5飜で満貫です。</p>' : '') + ([31, 32, 33].some((t) => cnt[t] >= 3) ? '<p>役牌も出来ています(+1飜)。</p>' : '');
      return {
        cat: 'yaku', kind: 'choice', title: 'どの役を狙う?', hand, g: mock({ hand, doraInd: [pool.take(rnd(27))], chars: [] }),
        sit: '13枚の手牌(まだテンパイしていません)。', prompt: 'この手牌で<b>いちばん狙いやすい役</b>はどれですか?',
        options: opts.map((x) => ({ id: x, html: yakuInfo(x)[0] })),
        grade(id) {
          return { r: id === ans ? 'ok' : 'ng', html: `<p>正解は <b>${yakuInfo(ans)[0]}</b>。</p><div class="cc"><div class="cc-b">${yakuInfo(ans)[1]}</div></div>${extra}${id !== ans ? `<p>あなたの答え「${yakuInfo(id)[0]}」: ${yakuInfo(id)[1]}</p>` : ''}` };
        },
      };
    }
    return null;
  }

  /* ====================================================================
     5) 待ち当て
     ==================================================================== */
  function genWait() {
    for (let tries = 0; tries < 400; tries++) {
      const pool = new Pool();
      const c = randomComplete({ honorP: 0.05, honorPair: 0.1 });
      const ts = flat(c);
      const cnt = new Array(34).fill(0);
      ts.forEach((t) => cnt[t]++);
      if (cnt.some((n) => n > 4)) continue;
      ts.splice(rnd(14), 1);
      const hand = pool.takeMany(ts);
      if (!hand) continue;
      sortTiles(hand);
      const counts = MJ.toCounts(hand);
      const ws = MJ.waits(counts.slice(), 0);
      if (!ws.length || ws.length > 3) continue;
      // 選択肢: 正解 + それらしい誤り
      const cands = new Map();
      const key = (a) => a.slice().sort((x, y) => x - y).join(',');
      cands.set(key(ws), ws);
      const near = (t, d) => (t < 27 && Math.floor((t + d) / 9) === Math.floor(t / 9) && t + d >= 0 ? t + d : null);
      for (let i = 0; i < 40 && cands.size < 4; i++) {
        let w = ws.slice();
        const m = rnd(3);
        if (m === 0) w = w.map((t) => near(t, pick([-1, 1, 3, -3])) ?? t);
        else if (m === 1) w = w.concat([pick(hand).t]);
        else w = w.slice(0, Math.max(1, w.length - 1)).concat([near(ws[0], pick([1, 2, -1, -2])) ?? ws[0]]);
        w = [...new Set(w)];
        if (!w.length || key(w) === key(ws)) continue;
        cands.set(key(w), w);
      }
      if (cands.size < 3) continue;
      const opts = MJ.shuffle([...cands.entries()]).slice(0, 4);
      if (!opts.some(([k]) => k === key(ws))) continue;
      const left = ws.reduce((a, w) => a + Math.max(0, 4 - counts[w]), 0);
      return {
        cat: 'wait', kind: 'choice', title: 'テンパイ! 待ちはどれ?', hand, g: mock({ hand, doraInd: [pool.take(rnd(27))] }),
        sit: '13枚の手牌はテンパイしています(あと1枚で上がり)。', prompt: '<b>上がり牌(待ち)</b>はどれですか?',
        options: opts.map(([k, w]) => ({ id: k, html: typesIcons(w) })),
        grade(id) {
          const okk = id === key(ws);
          return { r: okk ? 'ok' : 'ng', html: `<p>待ちは ${typesIcons(ws)}(自分の手の中に${ws.length === 1 ? '1種類' : ws.length + '種類'}、場に最大${left}枚)。</p><div class="cc-s">待ちの数え方: ①4面子1雀頭のうち「足りない1枚」を探す ②両面(23→1・4)・カンチャン(13→2)・ペンチャン(12→3)・シャンポン(同じ牌2組→どちらか)・単騎(1枚→同じ牌)。待ちは<b>多いほど上がりやすい</b>。</div>` };
        },
      };
    }
    return null;
  }

  /* ====================================================================
     6) 点数計算
     ==================================================================== */
  const c100 = (x) => Math.ceil(x / 100) * 100;
  function payText(basic, dealer, tsumo) {
    const p = MJ.payments({ basic }, dealer, tsumo, 0);
    if (!tsumo) return `${p.ron.toLocaleString('ja-JP')}点`;
    if (dealer) return `${p.each.toLocaleString('ja-JP')}点オール`;
    return `${p.fromOther.toLocaleString('ja-JP')}・${p.fromDealer.toLocaleString('ja-JP')}点`;
  }
  function genScore(kindWanted) {
    for (let tries = 0; tries < 800; tries++) {
      const pool = new Pool();
      const dealer = Math.random() < 0.3;
      const seatWind = dealer ? 0 : 1 + rnd(3);
      const nOpen = Math.random() < 0.7 ? 0 : 1 + rnd(2);
      const c = randomComplete({ honorP: 0.18, honorPair: 0.25 });
      const melds = [];
      let concealed = [];
      let bad = false;
      c.sets.forEach((s, i) => {
        if (i < nOpen) {
          const isShun = s[0] !== s[1];
          const tiles = pool.takeMany(s);
          if (!tiles) { bad = true; return; }
          melds.push({ kind: isShun ? 'chi' : 'pon', t: Math.min(...s), tiles });
        } else concealed.push(...s);
      });
      if (bad) continue;
      concealed.push(c.pair, c.pair);
      const winType = concealed[rnd(concealed.length)];
      const tsumo = Math.random() < 0.5;
      const menzen = nOpen === 0;
      const riichi = menzen && Math.random() < 0.6;
      const ind = pool.take(rnd(34));
      if (!ind) continue;
      const tiles = pool.takeMany(concealed);
      if (!tiles) continue;
      sortTiles(tiles);
      const ctx = { counts: MJ.toCounts(tiles), melds, winTile: winType, tsumo, riichi, ippatsu: false, roundWind: 0, seatWind, dora: [MJ.doraOf(ind.t)], ura: [], aka: 0 };
      const res = MJ.evaluate(ctx);
      if (!res || res.yakuman || res.han > 4 || res.han < 1) continue;
      const winObj = tiles.find((t) => t.t === winType);
      const rest = tiles.filter((t) => t !== winObj);
      const qk = kindWanted || pick(['han', 'fu', 'points']);
      const winInfo = { res, tsumo, pay: MJ.payments(res, dealer, tsumo, 0), honba: 0, winner: { seat: dealer ? 0 : 1 } };
      const sit = `<span class="chip dealer">東一局</span> ${dealer ? '親' : '子'}(${WINDS[seatWind]}家)の${tsumo ? '<b>ツモ</b>' : '<b>ロン</b>'}上がり${riichi ? '・<b>リーチ</b>あり' : ''}${melds.length ? `・<b>鳴き${melds.length}回</b>` : '・門前'}　ドラ表示牌 ${ic(ind.t)}　場風: 東`;
      const base = { cat: 'score', kind: 'choice', hand: rest, win: winObj, melds, g: mock({ hand: rest, doraInd: [ind], melds }), sit };
      const exp = `<ol class="expl-list">${MJ.Coach.explainScore(winInfo, { dealer: 0 }).map((l) => `<li>${l}</li>`).join('')}</ol>`;
      if (qk === 'han') {
        const ans = res.han;
        let opts = [...new Set([ans - 1, ans, ans + 1, ans + 2].filter((x) => x >= 1))].slice(0, 4);
        while (opts.length < 4) opts.push(Math.max(...opts) + 1);
        opts = MJ.shuffle(opts);
        return Object.assign(base, { title: '何飜?', prompt: '役とドラを数えて、<b>合計の飜数</b>を答えてください。(リーチ・ツモ・タンヤオ・役牌・ドラなど)', options: opts.map((x) => ({ id: String(x), html: `${x}飜` })),
          grade(id) { return { r: +id === ans ? 'ok' : 'ng', html: `<p>正解は <b>${ans}飜</b>。</p>${exp}` }; } });
      }
      if (qk === 'fu') {
        if (res.kind === 'chiitoi') continue;
        const ans = res.fu;
        const pool2 = [20, 25, 30, 40, 50, 60, 70];
        let opts = [ans];
        pool2.forEach((x) => { if (x !== ans && opts.length < 4 && Math.abs(x - ans) <= 20) opts.push(x); });
        opts = MJ.shuffle([...new Set(opts)]);
        if (opts.length < 3) continue;
        return Object.assign(base, { title: '何符?', prompt: `この手の<b>符</b>はいくつ? (飜数は${res.han}飜です。副底20符+門前ロン10+ツモ2+刻子・待ち・雀頭、を足して10符単位で切り上げ)`, options: opts.map((x) => ({ id: String(x), html: `${x}符` })),
          grade(id) { return { r: +id === ans ? 'ok' : 'ng', html: `<p>正解は <b>${ans}符</b>。</p>${exp}` }; } });
      }
      const ansB = res.basic;
      const ansT = payText(ansB, dealer, tsumo);
      const alt = new Set([ansT]);
      const tryAlt = (h, f) => { if (h >= 1 && f >= 20) alt.add(payText(MJ.basicPoints(h, f), dealer, tsumo)); };
      tryAlt(res.han + 1, res.fu); tryAlt(res.han - 1, res.fu); tryAlt(res.han, res.fu + 10); tryAlt(res.han, Math.max(20, res.fu - 10)); tryAlt(res.han + 1, res.fu + 10);
      const opts = MJ.shuffle([...alt].slice(0, 4));
      if (opts.length < 3 || !opts.includes(ansT)) continue;
      return Object.assign(base, { title: '点数はいくつ?', prompt: `この手は <b>${res.han}飜${res.fu}符</b> です。${dealer ? '親' : '子'}の${tsumo ? 'ツモ' : 'ロン'}の<b>点数</b>は?(基本点=符×2<sup>飜+2</sup>)`, options: opts.map((x) => ({ id: x, html: x })),
        grade(id) { return { r: id === ansT ? 'ok' : 'ng', html: `<p>正解は <b>${ansT}</b>。</p>${exp}` }; } });
    }
    return null;
  }

  /* ====================================================================
     7) 押すか引くか (リーチ者に対する押し引き)
     ==================================================================== */
  const PUSH_LABEL = { push: '押す(攻める)', mawashi: '回し打ち', fold: 'オリる' };
  const r100 = (x) => Math.round(x / 100) * 100;
  function genPush(goal, from) {
    const target = goal || pick(['push', 'mawashi', 'fold']);
    for (let tries = from || 0; tries < 700; tries++) {
      if (late()) return { more: () => genPush(target, tries) };
      const pool = new Pool();
      const rs = 1 + rnd(3);
      const dora = randTile(pool, 1);
      const hand = makeHand(pool, { replace: rnd(4), honorP: 0.08 });
      if (!hand) continue;
      const rivers = [[], [], [], []];
      for (let s = 1; s <= 3; s++) rivers[s] = randRiver(pool, (s === rs ? 9 : 8) + rnd(5));
      const dealer = rnd(4);
      const g = mock({ hand, doraInd: [dora], rivers, riichiIdx: { [rs]: rivers[rs].length - 1 - rnd(2) }, chars: MJ.shuffle(quizChars()).slice(0, 4), dealer });
      const an = A.analyze(g, g.players[0], { know: 2 });
      if (!an.opps.length || an.minSh < 0 || an.minSh > 3) continue;
      const push = A.byEff(an.evals.filter((e) => e.sh === an.minSh))[0];
      const sh = an.minSh;
      // 和了率の目安
      let left = 0;
      let value = 0, valueTxt = '';
      const doraN = hand.filter((h) => h.red).length + hand.filter((h) => g.doraInd.some((d) => MJ.doraOf(d.t) === h.t)).length;
      const oppDealer = rs === dealer;
      const meDealer = dealer === 0;
      if (sh === 0) {
        const c = an.c.slice(); c[push.t]--;
        const info = A.tenpaiValue(g, g.players[0], c, 0, true);
        if (!info || !info.best) continue;
        left = info.left;
        const r = info.best.res;
        value = meDealer ? c100(r.basic * 6) : c100(r.basic * 4);
        valueTxt = `リーチした場合 ${r.han}飜${r.fu}符 = <b>約${value}点</b>`;
      } else {
        left = push.ukeire.n;
        const han = 1 + doraN;
        const b = MJ.basicPoints(han, 30);
        value = meDealer ? c100(b * 6) : c100(b * 4);
        valueTxt = `役+ドラ${doraN}枚で約${han}飜 → 目安 <b>約${value}点</b>`;
      }
      const st = A.advisePush(g, g.players[0], an); // 正解は、対局中の 麻雀先生と 同じ判断
      if (!st || !st.pick) continue;
      const ans = st.kind === 'mid' ? 'mawashi' : st.kind;
      if (tries < 500 && ans !== target) continue;
      const shTxt = ['テンパイ(聴牌)', '1シャンテン', '2シャンテン', '3シャンテン'][sh];
      const opp = g.players[rs];
      const oppWind = ['東', '南', '西', '北'][g.seatWindOf(opp)];
      const info = `<ul class="cc-ul"><li>あなたの手: <b>${shTxt}</b>(${sh === 0 ? '待ち残り' : '有効牌'} <b>${left}枚</b>)</li><li>${valueTxt}${oppDealer ? '' : ''}</li></ul>`;
      return {
        cat: 'push', kind: 'choice', title: '押す? 引く?(押し引き)', hand, g, an, rs,
        sit: sitHTML(g, `<b>${opp.name}</b>(${oppWind}家${oppDealer ? '・親' : ''})がリーチ中`),
        prompt: `あなたは14枚の手牌です。${opp.name}のリーチに対して、<b>押す・回し打ち・オリる</b>のどれにしますか?<br><span class="cc-s">${PUSH_LABEL.push}=手を進める牌を切って勝負 / ${PUSH_LABEL.mawashi}=安全寄りに受けつつ進める / ${PUSH_LABEL.fold}=手を崩して安全牌だけ切る</span>`,
        options: ['push', 'mawashi', 'fold'].map((id) => ({ id, html: PUSH_LABEL[id] })),
        grade(id) {
          const okk = id === ans;
          const adj = (id === 'mawashi' || ans === 'mawashi');
          const dt = st.pick.danger ? `(${st.pick.danger.tag})` : '';
          const tip = ans === 'fold' ? `<b>${ic(st.pick.t)} ${tn(st.pick.t)}</b>${dt} のような 安全な牌で オリます。` : `この場面で 切るなら <b>${ic(st.pick.t)} ${tn(st.pick.t)}</b>${dt} です。`;
          return {
            r: okk ? 'ok' : adj ? 'near' : 'ng',
            html: `<p>おすすめは <b>${PUSH_LABEL[ans]}</b>。</p><p>${st.why}${tip}</p>${info}<div class="cc-s">対局中の 麻雀先生と 同じ考え方です。点差や順位で 変わることがあります。</div>`,
          };
        },
      };
    }
    return null;
  }

  /* ====================================================================
     8) リーチか ダマか
     ==================================================================== */
  function genRiichi() {
    // 麻雀先生と 同じ考え方: テンパイしたら 基本はリーチ。 かけないのは、フリテンと、あたり牌が 残っていないとき
    const r0 = Math.random(), target = r0 < 0.7 ? 'riichi' : r0 < 0.85 ? 'furiten' : 'dead';
    for (let tries = 0; tries < 800; tries++) {
      const pool = new Pool();
      const c = randomComplete({ honorP: 0.12, honorPair: 0.2 });
      const ts = flat(c);
      const cnt = new Array(34).fill(0);
      ts.forEach((t) => cnt[t]++);
      if (cnt.some((n) => n > 4)) continue;
      ts.splice(rnd(14), 1);
      const hand = pool.takeMany(ts);
      if (!hand) continue;
      sortTiles(hand);
      const counts = MJ.toCounts(hand);
      const ws = MJ.waits(counts.slice(), 0);
      if (!ws.length || ws.length > (target === 'dead' ? 2 : 3)) continue;
      const dora = randTile(pool, 1);
      const dealer = rnd(4);
      const rivers = [[], randRiver(pool, 4 + rnd(4)), randRiver(pool, 4 + rnd(4)), randRiver(pool, 4 + rnd(4))];
      if (target === 'furiten') { // 自分が前に捨てた牌に、待ちの牌が まじっている
        const x = pool.take(pick(ws));
        if (!x) continue;
        rivers[0] = randRiver(pool, 3 + rnd(3)).filter((h) => !ws.includes(h.t));
        rivers[0].splice(rnd(rivers[0].length + 1), 0, x);
      }
      if (target === 'dead') ws.forEach((w) => { while (pool.left(w) > 0) rivers[1 + rnd(3)].push(pool.take(w)); }); // 待ちの牌が、全部 見えている
      const aka = hand.filter((h) => h.red).length;
      const rows = ws.map((w) => {
        const cc = counts.slice(); cc[w]++;
        const res = MJ.evaluate({ counts: cc, melds: [], winTile: w, tsumo: false, riichi: false, ippatsu: false, roundWind: 0, seatWind: (0 - dealer + 4) % 4, dora: [MJ.doraOf(dora.t)], ura: [], aka });
        return { w, res, left: pool.left(w) };
      });
      const left = rows.reduce((a, r) => a + r.left, 0);
      if (target !== 'dead' && left === 0) continue;
      const noYaku = rows.some((r) => !r.res);
      const hanD = noYaku ? 0 : Math.min(...rows.map((r) => r.res.han));
      const ans = target === 'riichi' ? 'riichi' : 'dama';
      const bonus = [MJ.RULES.ippatsu && '一発', MJ.RULES.ura && '裏ドラ'].filter(Boolean).join('・');
      const why = target === 'furiten' ? 'あなたが 前に捨てた牌が 待ちに 入っているので <b>フリテン</b>です。ほかの人の牌で ロンできないので、<b>リーチはかけず</b>、手を 作り直せるようにします。'
        : target === 'dead' ? 'あたり牌が もう 1枚も 残っていません。リーチしても 上がれないので、<b>リーチはかけず</b>、手を 作り直します。'
        : noYaku ? 'ダマだと <b>役がなく、上がれない</b>待ちがあります。<b>リーチ</b>をかけて「リーチ」という役を つけましょう。'
        : `ダマでも ${hanD}飜ありますが、<b>リーチ</b>すると 1飜ふえて${bonus ? `(${bonus}も)` : ''}、もらえる点が 大きくなることが 多いです。テンパイしたら、基本は リーチです。`;
      const g = mock({ hand, doraInd: [dora], rivers, dealer, chars: MJ.shuffle(quizChars()).slice(0, 4) });
      const tbl = rows.map((r) => `<li>${ic(r.w)} (あと${r.left}枚): ${r.res ? r.res.yaku.filter((y) => !y.dora).map((y) => y.n).join('・') + (r.res.yaku.some((y) => y.dora) ? '+ドラ' : '') + ` = <b>${r.res.han}飜${r.res.fu}符</b>` : '<span class="bad">役なし(ダマでは ロンできない)</span>'}</li>`).join('');
      const note = target === 'furiten' ? `<br>あなたが 前に捨てた牌: ${g.players[0].discards.map((d) => ic(d.tile.t)).join('')}` : target === 'dead' ? `<br>${ws.map(ic).join('・')} は、捨て牌などに 全部 出ています。` : '';
      return {
        cat: 'riichi', kind: 'choice', title: 'リーチ? ダマ?', hand, g,
        sit: sitHTML(g, '全員ノーリーチ'), prompt: `<b>門前テンパイ</b>しました。<b>リーチ</b>をかけますか?${note}<br><span class="cc-s">待ち: ${typesIcons(ws)}(場にあと${left}枚)</span>`,
        options: [{ id: 'riichi', html: 'リーチ' }, { id: 'dama', html: 'ダマ(リーチしない)' }],
        grade(id) {
          return {
            r: id === ans ? 'ok' : 'ng',
            html: `<p>おすすめは <b>${ans === 'riichi' ? 'リーチ' : 'ダマ(リーチしない)'}</b>。</p><p>${why}</p><ul class="cc-ul">${tbl}</ul><div class="cc cc-help"><div class="cc-b"><b>目安</b>: テンパイしたら <b>基本はリーチ</b>。 フリテンと、あたり牌が 残っていないときは かけない。 点差が 大きく開いた 終盤などは、ダマにする考え方も あります。</div></div>`,
          };
        },
      };
    }
    return null;
  }

  /* ====================================================================
     9) 手なりのとき、孤立した「数牌」と「役牌」のどちらを切る?
     目安(ひとつの考え方): 序盤で、メンツが0・愚形(カンチャン・ペンチャン)が2つ以上 → 役牌を残して、鳴きも使う。
                         手が整っている → 数牌を残す(くっつく牌が多く、リーチに向く)
     ==================================================================== */
  const maxSets = (c) => {
    const a = c.slice();
    const rec = (i) => {
      while (i < 34 && a[i] === 0) i++;
      if (i >= 34) return 0;
      let best = 0;
      if (a[i] >= 3) { a[i] -= 3; best = Math.max(best, 1 + rec(i)); a[i] += 3; }
      if (i < 27 && i % 9 <= 6 && a[i + 1] > 0 && a[i + 2] > 0) { a[i]--; a[i + 1]--; a[i + 2]--; best = Math.max(best, 1 + rec(i)); a[i]++; a[i + 1]++; a[i + 2]++; }
      const keep = a[i]; a[i] = 0; best = Math.max(best, rec(i + 1)); a[i] = keep;
      return best;
    };
    return rec(0);
  };
  function genKeep() {
    const wantKeepNum = Math.random() < 0.5; // true: 手が整っている(数牌を残す) / false: メンツ0・愚形2つ以上(役牌を残す)
    for (let tries = 0; tries < 600; tries++) {
      const ts = [];
      const suitOf = () => rnd(3);
      if (wantKeepNum) {
        for (let i = 0; i < 2; i++) ts.push(...shun(suitOf(), rnd(7)));
        for (let i = 0; i < 2; i++) { const s = suitOf(), r = 1 + rnd(6); ts.push(s * 9 + r, s * 9 + r + 1); }
        const ps = suitOf(), pr = rnd(9); ts.push(ps * 9 + pr, ps * 9 + pr);
      } else {
        for (let i = 0; i < 2; i++) { const s = suitOf(); if (Math.random() < 0.6) { const r = rnd(7); ts.push(s * 9 + r, s * 9 + r + 2); } else if (Math.random() < 0.5) ts.push(s * 9, s * 9 + 1); else ts.push(s * 9 + 7, s * 9 + 8); }
        for (let i = 0; i < 2; i++) { const s = suitOf(), r = 1 + rnd(6); ts.push(s * 9 + r, s * 9 + r + 1); }
        for (let i = 0; i < 2; i++) { const s = suitOf(), r = rnd(9); ts.push(s * 9 + r, s * 9 + r); }
      }
      const c = new Array(34).fill(0); ts.forEach((t) => c[t]++);
      if (c.some((n) => n > 3)) continue;
      const sets = maxSets(c);
      if (wantKeepNum ? sets < 2 : sets !== 0) continue;
      // 数牌の候補(孤立: 同じ種類の前後2つ以内に、ほかの牌がない)
      const xs = []; for (let s = 0; s < 3; s++) for (let r = 2; r <= 6; r++) { const t = s * 9 + r; let near = false; for (let d = -2; d <= 2; d++) if (c[s * 9 + r + d] > 0) near = true; if (!near) xs.push(t); }
      if (!xs.length) continue;
      const X = pick(xs), H = 31 + rnd(3); // 三元牌(白・發・中)
      const pool = new Pool();
      const tiles = pool.takeMany(ts.concat([X, H]));
      if (!tiles) continue;
      sortTiles(tiles);
      const dora = randTile(pool, 1);
      const dealer = rnd(4);
      const rivers = [[], randRiver(pool, 2 + rnd(3)), randRiver(pool, 2 + rnd(3)), randRiver(pool, 2 + rnd(3))];
      const g = mock({ hand: tiles, doraInd: [dora], rivers, dealer, chars: MJ.shuffle(quizChars()).slice(0, 4) });
      const numT = tiles.find((h) => h.t === X), honT = tiles.find((h) => h.t === H);
      const cutAns = wantKeepNum ? 'hon' : 'num';
      const leftX = [X - 2, X - 1, X + 1, X + 2].reduce((a, t) => a + pool.left(t), 0);
      const why = wantKeepNum
        ? `手牌は、すでに<b>メンツが${sets}つ</b>あり、形が整っています。${ic(X)}のような<b>数牌</b>は、前後の牌とくっつきやすく(あと<b>${leftX}枚</b>)、<b>リーチ</b>に向かう手に合います。${ic(H)}は、2枚そろうまで、役になりません。`
        : `手牌は<b>メンツが0つ</b>で、<b>愚形</b>(カンチャン・ペンチャン)もあり、形が整っていません。${ic(H)}のような<b>役牌</b>は、あと1枚で<b>ポン</b>ができ、役がつきます。<b>鳴きを使う手</b>に向きます。${ic(X)}は、役もつかないので、先に切ります。`;
      return {
        cat: 'keep', kind: 'choice', title: '数牌と役牌、どっちを切る?', hand: tiles, g,
        sit: sitHTML(g, '全員ノーリーチ・序盤'),
        prompt: `序盤の<b>手なり</b>です。${ic(X)} と ${ic(H)} は、どちらも、まだ、ほかの牌と、つながっていません。<b>どちらを切りますか?</b>`,
        options: [{ id: 'num', html: `${ic(X)} ${tn(X)}を切る` }, { id: 'hon', html: `${ic(H)} ${tn(H)}を切る` }],
        grade(id) {
          const okk = id === cutAns;
          return {
            r: okk ? 'ok' : 'ng',
            html: `<p>手なりのときの目安は、<b>${wantKeepNum ? ic(H) + ' ' + tn(H) + 'を切る' : ic(X) + ' ' + tn(X) + 'を切る'}</b>です。</p><p>${why}</p><div class="cc cc-help"><div class="cc-b"><b>目安</b>: メンツが0つ・愚形が2つ以上 → 役牌を残す ／ 形が整っている → 数牌を残す。<br>ひとつの考え方で、場の状況によって、変わります。</div></div>`,
          };
        },
      };
    }
    return null;
  }

  /* ---------- カテゴリ一覧 ---------- */
  MJ.DRILLS = [
    { id: 'eff', icon: '✂️', name: '何を切る?(牌効率)', level: '入門', desc: '14枚の手牌から、テンパイに近づく牌を選びます。有効牌の数と、切る順番の基本が身につきます。', gen: genEff },
    { id: 'yaku', icon: '🎯', name: '狙える役はどれ?', level: '入門', desc: 'タンヤオ・七対子・混一色・役牌・ピンフ・対々和・三暗刻・一気通貫・三色。手牌の形から役を見つけます。', gen: genYaku },
    { id: 'def', icon: '🛡', name: '安全牌を選ぼう(守備)', level: '入門〜中級', desc: 'リーチ者がいる場面で、現物・スジ・中スジ・カベ・字牌の見え枚数を使って、いちばん安全な牌を選びます。', gen: () => genDef() },
    { id: 'call', icon: '🔔', name: '鳴く?見送る?', level: '入門〜中級', desc: 'ポン・チーできる場面で、役がつくか・手が進むかを見て、鳴くか見送るかを判断します。', gen: genCall },
    { id: 'wait', icon: '👀', name: '待ちを当てよう', level: '入門', desc: 'テンパイ形から上がり牌(待ち)を探します。両面・カンチャン・シャンポンなど待ちの形が分かります。', gen: genWait },
    { id: 'score', icon: '🧮', name: '点数計算ドリル', level: '入門〜中級', desc: '飜数・符・点数を、ランダムな上がり形で練習。答え合わせで計算のしくみが一手ずつ分かります。', gen: () => genScore() },
    { id: 'push', icon: '⚖️', name: '押すか引くか', level: '中級', desc: '相手がリーチ。自分の手の進み具合・打点・危険度を比べて「押す・回し打ち・オリる」を判断します。', gen: genPush },
    { id: 'riichi', icon: '🔥', name: 'リーチかダマか', level: '中級', desc: 'テンパイしたとき、リーチをかけるか。フリテンや 待ちの残りを よく見て 判断します。', gen: genRiichi },
    { id: 'keep', icon: '🀄', name: '数牌と役牌、どっちを切る?(手なり)', level: '入門〜中級', desc: '序盤で、孤立した数牌と役牌のどちらを切るか。手が整っていれば数牌を残し、バラバラなら役牌を残す目安を覚えます。', gen: genKeep },
  ];
  MJ.DRILL_THEMES = THEMES;
  MJ.Drill = { until: 0, Pool, mock, genKeep, genEff, genDef, genCall, genYaku, genWait, genScore, genPush, genRiichi };
})(typeof window !== 'undefined' ? window : globalThis);
