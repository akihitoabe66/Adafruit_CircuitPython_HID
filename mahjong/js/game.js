/* 対局の進行 (4人麻雀・東風戦/1局) */
(function (G) {
  const MJ = (G.MJ = G.MJ || {});
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  const c100 = (x) => Math.ceil(x / 100) * 100;

  MJ.Game = class Game {
    constructor(cfg) {
      this.cfg = cfg;
      this.ui = cfg.ui || null;
      this.fast = !!cfg.fast;
      this.mode = cfg.mode || 'free';
      this.length = cfg.length || MJ.RULES.length || 'east'; // 'east' | 'south' | 'single'
      const me = { id: 0, name: 'あなた', short: 'あなた', level: 0, style: 'balanced', img: `img/you/${String(MJ.youIndex()).padStart(2, '0')}.webp`, face: `img/you/${String(MJ.youIndex()).padStart(2, '0')}.webp`, lines: {} };
      const chars = [me].concat(cfg.chars);
      this.players = chars.map((ch, i) => ({
        seat: i, char: ch, name: ch.short, isHuman: i === 0 && !cfg.allCpu, score: MJ.RULES.start || 25000,
        hand: [], melds: [], discards: [], discardTypes: new Set(),
      }));
      if (cfg.allCpu) this.players[0].char = Object.assign({}, MJ.CHARS[cfg.cpuLevelSeat0 || 0], { level: cfg.cpuLevel || 3 });
      this.dealer = 0;
      this.kyoku = 0;
      this.honba = 0;
      this.kyotaku = 0;
      this.roundWind = 0;
      this.handCount = 0;
      this.winCnt = [0, 0, 0, 0]; // 対局中に上がった回数(焼き鳥の判定に使う)
      this.yaki = null;
      this.log = [];
      this.stopped = false;
    }

    seatWindOf(p) { return (p.seat - this.dealer + 4) % 4; }
    wait(ms) { // 音量の板が開いている間(MJ.paused)は、CPUの動きも止める
      if (this.fast) return Promise.resolve();
      return sleep(ms).then(async () => { while (MJ.paused && !this.stopped) await sleep(120); });
    }
    sync() { if (this.ui) this.ui.render(this); }
    async banner(p, text, opt) { if (this.ui) await this.ui.banner(this, p, text, opt); }
    sfx(name) { if (this.ui && this.ui.sfx) this.ui.sfx(name); }
    speak(p, key, tsumo) { if (this.ui && !p.isHuman && p.char.lines && p.char.lines[key]) this.ui.speak(this, p, key === 'win' ? MJ.winWords(p.char.lines[key], tsumo) : p.char.lines[key]); }

    /* ---------- 全体進行 ---------- */
    async run() {
      if (this.ui && this.ui.dice && !this.resumed) { // 対局のはじめ: サイコロを振って、最初の親(東家)を決める
        const d = await this.ui.dice(this, true);
        if (this.stopped) return null;
        if (d !== null && d !== undefined) this.dealer = d;
      }
      for (;;) {
        if (this.ui && MJ.Rank) MJ.Rank.write(this); // 局のはじめごとに、自動セーブ
        if (this.ui && MJ.sdFlush) MJ.sdFlush(); // 1局の区切り: SDカードへ(変更があるときだけ・20秒に1回まで)
        if (this.handCount > 0 && this.ui && !this.resumeMid) { this.blankTable(); if (this.ui.kyokuSlam) { await this.ui.kyokuSlam(this); if (this.stopped) return null; } } // 次の局の配牌まで、前の局の牌を見せない。局の名前は、サイコロの前に出す
        const r = await this.playHand();
        this.cp = null; // 局が終わったら、途中の記憶は消す
        const doneStop = this.stopped && r && r.after; // 結果の画面でホームへ戻った: 局は終わっているので、結果(点数・記録)は、ふつうに残す
        if (this.stopped && !doneStop) return null;
        this.handCount++;
        if (this.ui) this.logHand(r);
        let renchan;
        if (r.type === 'draw') { renchan = r.dealerTenpai; this.honba++; }
        else {
          renchan = r.wins.some((w) => w.winner.seat === this.dealer);
          this.honba = renchan ? this.honba + 1 : 0;
        }
        let end = (MJ.RULES.tobi && this.players.some((p) => p.score < 0)) || this.handCount >= 32;
        if (this.length === 'single') end = true;
        if (!renchan) { this.dealer = (this.dealer + 1) % 4; this.kyoku++; }
        if (this.length === 'east' && this.kyoku >= 4) end = true;
        if (this.length === 'south' && this.kyoku >= 8) end = true;
        this.roundWind = Math.min(1, Math.floor(this.kyoku / 4));
        if (doneStop) { if (end) { if (MJ.Rank && !this.practice) MJ.Rank.clearSave(); if (this.ui && this.ui.clearSaves && !this.practice) this.ui.clearSaves(); } else if (this.ui && this.ui.askSave) await this.ui.askSave(this); return null; } // 終わった対局は、つづきを消す / そうでなければ、次の局のはじめを、自動セーブ
        if (!end && this.ui && this.ui.askSave) { await this.ui.askSave(this); if (this.stopped) return null; } // 局の結果のあと: 「セーブして次の局へ」(ネイティブ版だけが持つ画面)
        if (end) {
          if (this.ui && MJ.Rank && !this.practice) MJ.Rank.clearSave(); // 終わった対局には、戻れない
          this.yaki = null;
          if (MJ.RULES.yakitori) { // 焼き鳥: 一度も上がれなかった人は、上がった人に1000点ずつ払う(全員が上がれなかったときは、なし)
            const yk = this.players.filter((p) => !this.winCnt[p.seat]), ok = this.players.filter((p) => this.winCnt[p.seat]);
            if (yk.length && ok.length) { const d = [0, 0, 0, 0]; yk.forEach((a) => ok.forEach((b) => { d[a.seat] -= 1000; d[b.seat] += 1000; })); this.players.forEach((p) => { p.score += d[p.seat]; }); this.yaki = { seats: yk.map((p) => p.seat), delta: d }; }
          }
          const order = this.players.slice().sort((a, b) => b.score - a.score || a.seat - b.seat);
          const final = { order, results: order.map((p, i) => ({ p, rank: i + 1 })), yaki: this.yaki };
          if (this.ui) await this.ui.gameEnd(this, final);
          return final;
        }
      }
    }

    /* 続きから始めるための、最小限の状態(局・本場・点数・相手) */
    snapshot() { return { v: 1, length: this.length, chars: this.players.slice(1).map((p) => p.char.id), dealer: this.dealer, kyoku: this.kyoku, honba: this.honba, kyotaku: this.kyotaku, roundWind: this.roundWind, handCount: this.handCount, scores: this.players.map((p) => p.score), wc: this.winCnt.slice(), town: this.town, ease: this.ease, bgm: this.ui && this.ui.bgmTrack ? this.ui.bgmTrack() : undefined }; }

    /* 局の途中の記憶(番のはじまりの状態)。牌は番号(id)だけで持つ */
    capture(cur, drawMode) {
      const id = (t) => (t ? t.id : null), ids = (a) => (a || []).map(id);
      return {
        snap: this.snapshot(), cur, drawMode, live: ids(this.live), dead: ids(this.dead), rinCount: this.rinCount, kans: this.kans, kanSeats: (this.kanSeats || []).slice(), seq: this.seq, doraInd: ids(this.doraInd),
        lastDiscard: this.lastDiscard ? { by: this.lastDiscard.by, seq: this.lastDiscard.d.seq } : null,
        discardLog: this.discardLog.map((x) => ({ seq: x.seq, tile: x.tile.id, by: x.by })),
        players: this.players.map((p) => ({
          hand: ids(p.hand), flowers: ids(p.flowers), drawn: id(p.drawn), melds: p.melds.map((m) => ({ kind: m.kind, t: m.t, tiles: ids(m.tiles), from: m.from, called: id(m.called), live: m.live })),
          discards: p.discards.map((d) => ({ tile: d.tile.id, riichi: !!d.riichi, called: !!d.called, seq: d.seq })),
          riichi: !!p.riichi, riichiPending: !!p.riichiPending, riichiSeq: p.riichiSeq, ippatsu: !!p.ippatsu, doubleRiichi: !!p.doubleRiichi, tempFuriten: !!p.tempFuriten, riichiFuriten: !!p.riichiFuriten, kuikae: (p.kuikae || []).slice(), score: p.score,
        })),
      };
    }
    restoreMid(c) {
      const reg = {}, mk = (i) => (i == null ? null : reg[i] || (reg[i] = i >= 136 ? { id: i, t: 34 + (i - 136), red: false, flower: true } : { id: i, t: i >> 2, red: MJ.isRedId(i) })), mkA = (a) => (a || []).map(mk);
      this.blank = false; this.live = mkA(c.live); this.dead = mkA(c.dead); this.rin = this.dead.slice(0, 4); this.rinCount = c.rinCount || 0;
      this.doraAll = [4, 6, 8, 10, 12].map((i) => this.dead[i]); this.uraAll = [5, 7, 9, 11, 13].map((i) => this.dead[i]);
      this.doraInd = mkA(c.doraInd); this.kans = c.kans || 0; this.kanSeats = (c.kanSeats || []).slice(); this.seq = c.seq || 0; this.humanReview = null; this.humanLog = []; this.lastFlowers = null;
      this.discardLog = c.discardLog.map((x) => ({ seq: x.seq, tile: mk(x.tile), by: x.by }));
      this.lastDiscard = null;
      this.players.forEach((p, i) => {
        const q = c.players[i];
        p.hand = mkA(q.hand); p.flowers = mkA(q.flowers); p.drawn = mk(q.drawn);
        p.melds = q.melds.map((m) => ({ kind: m.kind, t: m.t, tiles: mkA(m.tiles), from: m.from, called: mk(m.called), live: m.live }));
        p.discards = q.discards.map((d) => ({ tile: mk(d.tile), riichi: d.riichi, called: d.called, seq: d.seq }));
        p.discardTypes = new Set(p.discards.map((d) => d.tile.t));
        p.riichi = q.riichi; p.riichiPending = q.riichiPending; p.riichiSeq = q.riichiSeq; p.ippatsu = q.ippatsu; p.doubleRiichi = !!q.doubleRiichi; p.tempFuriten = q.tempFuriten; p.riichiFuriten = q.riichiFuriten; p.kuikae = q.kuikae || []; p.score = q.score; p.lastSay = '';
        this.sortHand(p);
      });
      if (c.lastDiscard) { const pl = this.players[c.lastDiscard.by], d = pl && pl.discards.find((x) => x.seq === c.lastDiscard.seq); if (d) this.lastDiscard = { tile: d.tile, by: c.lastDiscard.by, d }; }
    }

    /* 局と局のあいだ: 前の局の手牌・河・副露・ドラ表示牌を、卓から消す(次の配牌までの間に、前の局の牌が見えて紛らわしいため) */
    blankTable() {
      for (const p of this.players) { p.hand = []; p.melds = []; p.discards = []; p.flowers = []; p.riichi = false; p.drawn = null; p.discardTypes = new Set(); }
      this.doraInd = []; this.lastDiscard = null; this.blank = true;
      this.sync();
    }

    /* 最終局(オーラス): 東風戦=東四局 / 南風戦=南四局 */
    isOras() { return (this.length === 'east' && this.kyoku === 3) || (this.length === 'south' && this.kyoku === 7); }

    kyokuLabel() { const K = ['一', '二', '三', '四', '五', '六', '七', '八', '九']; return `${MJ.windName(this.roundWind)}${K[this.kyoku % 4]}局${this.honba ? ' ' + (K[this.honba - 1] || this.honba) + '本場' : ''}`; }

    setupHand() {
      this.blank = false;
      const wall = MJ.buildWall({ flower: !!MJ.RULES.flower });
      this.dead = wall.splice(0, 14);
      this.live = wall;
      this.rin = this.dead.slice(0, 4);
      this.rinCount = 0;
      this.doraAll = [4, 6, 8, 10, 12].map((i) => this.dead[i]);
      this.uraAll = [5, 7, 9, 11, 13].map((i) => this.dead[i]);
      this.doraInd = [this.doraAll[0]];
      this.kans = 0; this.kanSeats = [];
      this.discardLog = [];
      this.seq = 0;
      this.lastDiscard = null;
      this.humanReview = null;
      this.humanLog = [];
      for (const p of this.players) {
        p.hand = this.live.splice(0, 13);
        p.flowers = [];
        p.melds = [];
        p.discards = [];
        p.discardTypes = new Set();
        p.riichi = false;
        p.riichiPending = false;
        p.riichiSeq = -1;
        p.ippatsu = false;
        p.doubleRiichi = false;
        p.tempFuriten = false;
        p.riichiFuriten = false;
        p.kuikae = [];
        p.drawn = null;
        p.lastSay = '';
        this.takeFlowers(p, true);
        this.sortHand(p);
      }
    }
    /* 季節牌: 手牌に入った季節牌は、その場で脇に出し(抜き)、山の最後尾から1枚補う。1枚ごとに1飜(花牌)。補った牌も季節牌なら、くり返す */
    takeFlowers(p, quiet) {
      let n = 0;
      for (;;) {
        const i = p.hand.findIndex((h) => h.t >= 34);
        if (i < 0) break;
        p.flowers.push(p.hand.splice(i, 1)[0]); n++;
        const r = this.live.pop();
        if (r) p.hand.push(r);
      }
      return n;
    }
    sortHand(p) { p.hand.sort((a, b) => a.t - b.t || a.id - b.id); }

    draw(p) {
      let t = this.live.shift();
      let fl = 0;
      while (t && t.t >= 34) { p.flowers.push(t); fl++; t = this.live.pop(); } // 引いたのが季節牌なら、脇に出して、山の最後尾から補う
      this.lastFlowers = fl;
      if (!t) return false; // 補う牌がない(山が尽きた)
      p.hand.push(t);
      p.drawn = t;
      if (p.isHuman) this.sfx('draw');
      return true;
    }
    drawRinshan(p) {
      const t = this.rin[this.rinCount++];
      this.live.pop();
      p.hand.push(t);
      p.drawn = t;
      this.doraInd.push(this.doraAll[this.doraInd.length]);
    }

    /* ---------- 評価ctx ---------- */
    buildCtx(p, tile, tsumo, extra = {}) {
      const counts = MJ.toCounts(p.hand);
      let aka = 0;
      for (const h of p.hand) if (h.red) aka++;
      for (const m of p.melds) for (const h of m.tiles) if (h.red) aka++;
      if (!tsumo) { counts[tile.t]++; if (tile.red) aka++; }
      return Object.assign({
        counts, melds: p.melds, winTile: tile.t, tsumo, riichi: p.riichi, ippatsu: p.ippatsu, doubleRiichi: !!(p.riichi && p.doubleRiichi),
        chankan: !tsumo && !!this.robbing && this.robbing === tile, // 加カンされた牌でのロン(槍槓)
        roundWind: this.roundWind, seatWind: this.seatWindOf(p),
        haitei: tsumo && this.live.length === 0 && !extra.rinshan,
        houtei: !tsumo && this.live.length === 0,
        flowers: (p.flowers || []).length,
        rinshan: !!extra.rinshan,
        dora: this.doraInd.map((d) => MJ.doraOf(d.t)),
        ura: p.riichi ? this.uraAll.slice(0, this.doraInd.length).map((d) => MJ.doraOf(d.t)) : [],
        aka,
      }, extra);
    }
    menzen(p) { return p.melds.every((m) => m.kind === 'ankan'); }

    isFuriten(q) {
      if (q.tempFuriten || q.riichiFuriten) return true;
      const ws = MJ.waits(MJ.toCounts(q.hand), q.melds.length);
      return ws.some((w) => q.discardTypes.has(w));
    }

    /* ---------- 自分の手番の選択肢 ---------- */
    selfOptions(p, st) {
      const f = p.melds.length;
      const c = MJ.toCounts(p.hand);
      const o = { tsumo: null, riichi: [], ankan: [], kakan: [], afterCall: !!st.afterCall, forbid: p.kuikae || [] };
      if (st.afterCall) return o;
      if (MJ.shanten(c, f) === -1) {
        const res = MJ.evaluate(this.buildCtx(p, p.drawn, true, { rinshan: st.rinshan }));
        if (res) o.tsumo = res;
        else o.tsumoNoYaku = true;
      }
      const types = [...new Set(p.hand.map((h) => h.t))];
      if (this.menzen(p) && !p.riichi && p.score >= 1000 && this.live.length >= 4) {
        for (const t of types) {
          c[t]--;
          if (MJ.shanten(c, f) === 0) o.riichi.push(t);
          c[t]++;
        }
      }
      if (this.kans < 4 && this.live.length > 0) {
        for (const t of types) {
          if (c[t] === 4) {
            if (!p.riichi) o.ankan.push(t);
            else if (p.drawn && t === p.drawn.t) {
              const c13 = c.slice(); c13[t]--;
              const w1 = MJ.waits(c13, f);
              const c10 = c.slice(); c10[t] -= 4;
              const w2 = MJ.waits(c10, f + 1);
              if (w1.length === w2.length && w1.every((x) => w2.includes(x))) o.ankan.push(t);
            }
          }
        }
        if (!p.riichi) for (const m of p.melds) if (m.kind === 'pon' && c[m.t] >= 1) o.kakan.push(m.t);
      }
      return o;
    }

    async decideSelf(p, opts, st) {
      if (p.isHuman) return this.ui.askSelf(this, p, opts, st);
      if (this.ui) await sleep(0); // 重い計算の前に、一度画面と入力を回す(カーソルが引っかからないように)
      const tk0 = Date.now(); const act = p.coachType ? MJ.AI.coachSelf(this, p, opts, p.coachType, { saki: !!p.coachSaki }) : MJ.AI.chooseSelf(this, p, opts);
      const took = Date.now() - tk0; // 考えるのにかかった時間は、そのあとの待ちから引く(間が長くなりすぎないように)
      if (this.cfg.cpuDelay != null) { await this.wait(this.cfg.cpuDelay); return act; }
      // 考える時間にゆらぎを持たせる: 引いた牌をそのまま切るときは短め、手を入れかえるときは長め。ときどき、じっくり考える
      const r = Math.random();
      const swap = act.tile && p.drawn && act.tile !== p.drawn;
      const sp = MJ.cpuSpeed();
      let ms;
      if (sp === 'fast') ms = (swap ? 300 : 200) + r * 80; // 高速: トントントンと進む
      else if (sp === 'think') { // 思考: ゆっくり。ためらいが、セリフで見える
        ms = swap ? 2000 + r * 1000 : 1500 + r * 900;
        if (r > 0.88) ms += 1000 + Math.random() * 1000;
        const h = this.ui && this.ui.hesitate ? this.hesitation(p, act, opts) : null;
        if (h) { ms = Math.max(ms, h.ms); this.ui.hesitate(this, p, h); }
      } else { // ふつう(人間らしい間)
        ms = swap ? 1100 + r * 1000 : 700 + r * 600;
        if (r > 0.88) ms += 1200 + Math.random() * 1200;
      }
      if (sp !== 'fast' && this.ui && this.players.every((q) => q.discards.length === 0)) ms += 700; // この局の はじめの1枚: 配牌のあと、セリフ → 少し間 → 「タン!」と捨てる(すぐ捨てない)
      if (!MJ.noReview && this.watching && (p.seat === 0 || this.openHands) && this.ui && this.ui.watchNote) { try { this.ui.watchNote(this, p, act); } catch (e) { /* ignore */ } ms = Math.max(ms, 3600); } // 観戦: 下の席の打牌は、理由を読む時間をとる
      await this.wait(Math.max(60, ms - took));
      return act;
    }
    /* 思考モード: CPUがためらう場面 → リーチを迷う(テンパイ) / リーチ者がいるときに、現物でない牌を切る */
    hesitation(p, act, opts) {
      if (opts && opts.riichi && opts.riichi.length && !p.riichi) return { kind: 'riichi', ms: 2800 + Math.random() * 900 };
      if (act.tile && !p.riichi && Math.random() < 0.45) {
        const t = act.tile.t;
        if (this.players.some((q) => q !== p && q.riichi && !q.discardTypes.has(t))) return { kind: 'danger', ms: 2300 + Math.random() * 700 };
      }
      return null;
    }

    /* 麻雀先生の評価に使う、あなたの1局ぶんの記録(直近20局) */
    logHand(r) {
      try {
        const me = this.players.find((p) => p.isHuman); if (!me || this.practice) return; // 練習対局は 記録しない
        const win = r.type === 'win' ? r.wins.find((w) => w.winner === me) : null;
        const dealt = r.type === 'win' ? r.wins.find((w) => w.loser === me) : null;
        const faced = this.players.some((p) => p !== me && p.riichi);
        const l = JSON.parse(localStorage.getItem('mj_hlog') || '[]');
        l.push([win ? 1 : 0, dealt ? 1 : 0, me.riichi ? 1 : 0, me.melds.some((m) => m.kind !== 'ankan') ? 1 : 0, win ? Math.max(0, r.delta[me.seat]) : 0, faced ? 1 : 0, dealt && dealt.winner.riichi ? 1 : 0]);
        while (l.length > 20) l.shift();
        localStorage.setItem('mj_hlog', JSON.stringify(l));
      } catch (e) { /* ignore */ }
    }

    /* ---------- 1局 ---------- */
    async playHand() {
      if (this.ui && MJ.perf) MJ.perf._handAt = performance.now(); // 配牌から、手牌が画面に見えるまでを測る
      let cur = this.dealer;
      let drawMode = 'normal'; // normal | none (鳴き後) | rinshan
      const mid = this.resumeMid; this.resumeMid = null;
      if (mid) { // 局の途中から、つづける: 山・手牌・河などを、もとにもどす(配牌や、局のはじまりの演出は、とばす)
        this.restoreMid(mid); cur = mid.cur; drawMode = mid.drawMode; this.resumed = false; this.turn = cur; this.sync();
        if (this.ui && this.ui.resumeBgm) this.ui.resumeBgm(this); // 局の途中からの再開は handStart を通らないので、対局の曲を、ここで流す
        if (this.ui && this.ui.padHand) this.ui.padHand();
      } else {
      this.setupHand();
      this.turn = -1; // 配牌のあいだは、だれの番でもない(前の局の最後の人が光ったままにならないように)
      if (this.ui) await this.ui.handStart(this);
      if (this.ui && MJ.Banter) MJ.Banter.handStart(this);
      if (this.ui && this.ui.dealPrep) this.ui.dealPrep(this);
      this.sync();
      if (this.ui && this.ui.dealAnim) await this.ui.dealAnim(this); // 配牌のアニメ(4牌ずつ流れる)
      this.resumed = false; // 「つづきから」の印は、最初の1局だけ。2局目以降は、ふつうに配牌のアニメを見せる
      if (this.stopped) return { type: 'draw', dealerTenpai: false };
      if (this.ui && this.ui.padHand) this.ui.padHand(); // コントローラーのカーソルを、手牌に
      }
      for (;;) {
        if (this.stopped) return { type: 'draw', dealerTenpai: false };
        if (this.ui) this.cp = this.capture(cur, drawMode); // 番のはじまりごとに、いまの状態を記憶(途中でホームへ戻っても、ここからつづけられる)
        const p = this.players[cur];
        this.turn = cur;
        let rinshan = false;
        const afterCall = drawMode === 'none';
        if (drawMode === 'normal') {
          if (this.live.length === 0) return this.exhaustive();
          if (this.draw(p) === false) return this.exhaustive();
          if (this.lastFlowers && this.ui && this.ui.flowerFx) await this.ui.flowerFx(this, p, this.lastFlowers);
          if (this.ui && MJ.Banter && MJ.Banter.ippatsuAvoided) MJ.Banter.ippatsuAvoided(this, p);
        } else if (drawMode === 'rinshan') { this.drawRinshan(p); rinshan = true; }
        drawMode = 'normal';
        p.tempFuriten = p.riichi ? p.tempFuriten : false;
        this.sync();

        let tile = null, declare = false;
        for (;;) {
          const opts = this.selfOptions(p, { afterCall, rinshan });
          let act;
          if (p.riichi && !opts.tsumo && !opts.ankan.length) { await this.wait(p.isHuman ? 1100 : (MJ.cpuSpeed() === 'fast' ? 220 : 1000 + Math.random() * 300)); act = { act: 'discard', tile: p.drawn }; }
          else act = await this.decideSelf(p, opts, { afterCall, rinshan });
          if (this.stopped) return { type: 'draw', dealerTenpai: false };
          if (act.act === 'tsumo') return this.winTsumo(p, opts.tsumo, rinshan);
          if (act.act === 'ankan' || act.act === 'kakan') {
            const robbed = await this.doKan(p, act);
            if (robbed) return robbed;
            rinshan = true;
            this.sync();
            continue;
          }
          tile = act.tile;
          declare = act.act === 'riichi';
          break;
        }
        await this.doDiscard(p, tile, declare);
        const r = await this.reactions(p, tile);
        if (r.type === 'ron') return r.result;
        if (r.type === 'call') {
          cur = r.caller.seat;
          drawMode = r.kind === 'kan' ? 'rinshan' : 'none';
        } else cur = (cur + 1) % 4;
      }
    }

    async doKan(p, act) {
      if (act.act === 'ankan') {
        const tiles = p.hand.filter((h) => h.t === act.t);
        p.hand = p.hand.filter((h) => h.t !== act.t);
        p.melds.push({ kind: 'ankan', t: act.t, tiles, from: -1 });
      } else {
        const m = p.melds.find((x) => x.kind === 'pon' && x.t === act.t);
        const i = p.hand.findIndex((h) => h.t === act.t);
        const tl = p.hand.splice(i, 1)[0];
        m.tiles.push(tl);
        m.kind = 'kakan';
      }
      p.drawn = null;
      if (this.ui && MJ.Banter && MJ.Banter.kan) MJ.Banter.kan(this, p);
      this.sortHand(p);
      this.sync();
      await this.banner(p, 'カン');
      if (act.act === 'kakan') { const r = await this.chankan(p, act.t); if (r) return r; } // 加カンの牌は、ロン(槍槓)できる
      this.kans++; (this.kanSeats || (this.kanSeats = [])).push(p.seat);
      for (const q of this.players) q.ippatsu = false; // カンが 成立してから 一発を消す(槍槓のときは、一発が残る)
      this.drawRinshan(p);
      return null;
    }

    /* 槍槓: 加カンで足した牌を、ほかの人が ロンできる。 ロンがあれば 局の結果を返す(カンは不成立で ポンに戻る)。 なければ null */
    async chankan(p, t) {
      const m = p.melds.find((x) => x.kind === 'kakan' && x.t === t), tile = m.tiles[m.tiles.length - 1];
      this.robbing = tile; this.reacting = true;
      try {
        const decs = [];
        for (let k = 1; k <= 3; k++) {
          const q = this.players[(p.seat + k) % 4];
          const o = this.reactOptions(q, p, tile, true);
          if (!o.ron && !o.ronBlock) continue;
          let d = { act: 'pass' };
          if (q.isHuman) d = await this.ui.askReact(this, q, o);
          else if (o.ron) { if (this.ui) await sleep(0); d = MJ.AI.chooseReact(this, q, o); }
          if (this.stopped) return { type: 'draw', dealerTenpai: false };
          if (o.ron && d.act !== 'ron') { q.tempFuriten = true; if (q.riichi) q.riichiFuriten = true; }
          decs.push({ q, d });
        }
        const rq = decs.filter((x) => x.d.act === 'ron').map((x) => x.q);
        if (!rq.length) return null;
        m.tiles.pop(); m.kind = 'pon';
        if (rq.length >= 3 && MJ.RULES.doubleRon && MJ.RULES.sanchahou) return await this.abortDraw('三家和');
        return await this.winRon(p, tile, MJ.RULES.doubleRon ? rq : [rq[0]]);
      } finally { this.robbing = null; this.reacting = false; }
    }

    async doDiscard(p, tile, riichi) {
      if (this.ui && this.ui.clearSays) this.ui.clearSays(); // 牌を捨てる瞬間に、出ている吹き出し(考え中のセリフなど)を消して、捨て牌を見せる
      if (p.isHuman && !MJ.noReview) this.recordHumanReview(p, tile); // 専用機(native)は この記録を 使わない: 自分が牌を切るたびの 重い計算を しない
      const i = p.hand.indexOf(tile);
      p.hand.splice(i, 1);
      p.drawn = null;
      p.kuikae = [];
      p.ippatsu = false;
      p.tempFuriten = false;
      this.sfx('discard');
      const d = { tile, riichi: !!riichi, called: false, seq: ++this.seq };
      p.discards.push(d);
      p.discardTypes.add(tile.t);
      this.discardLog.push({ seq: d.seq, tile, by: p.seat });
      this.lastDiscard = { tile, by: p.seat, d };
      this.sortHand(p);
      if (this.ui && !p.riichi && MJ.AI.prewarm) MJ.AI.prewarm(this, p); // 次の番のために、裏で少しずつ下ごしらえ
      if (this.ui && MJ.Banter && !riichi) MJ.Banter.discard(this, p, tile);
      if (riichi) {
        p.riichiPending = true;
        p.doubleRiichi = p.discards.length === 1 && this.players.every((q) => !q.melds.length); // 最初の捨て牌で、だれも鳴いていなければ ダブルリーチ
        this.sync();
        this.speak(p, 'riichi');
        await this.banner(p, 'リーチ');
        if (this.ui && MJ.Banter) MJ.Banter.riichi(this, p);
      } else this.sync();
      if (!p.isHuman) await this.wait(MJ.cpuSpeed() === 'fast' ? 40 : 120);
    }

    recordHumanReview(p, tile) {
      const others = this.players.filter((q) => q !== p);
      const opps = others.filter((q) => q.riichi);
      // ---- 従来: リーチ者がいるときの放銃用データ ----
      this.humanReview = null;
      let pub = null; // 対局中に見える情報だけ(リーチ者に対する危険度)
      if (opps.length) {
        const an = MJ.AI.analyze(this, p);
        const e = an.evals.find((x) => x.t === tile.t);
        if (e && e.danger) {
          const safer = MJ.AI.bySafety(an.evals).filter((x) => x.t !== tile.t && x.danger.score < e.danger.score).slice(0, 2);
          this.humanReview = { t: tile.t, danger: e.danger, safer: safer.map((x) => ({ t: x.t, tag: x.danger.tag })), opps: opps.map((q) => q.name), seq: this.seq + 1 };
          const b0 = MJ.AI.bySafety(an.evals)[0];
          pub = { opps: opps.map((q) => q.name), tag: e.danger.tag, score: Math.round(e.danger.score), safest: b0 && b0.t !== tile.t ? { t: b0.t, tag: b0.danger.tag, score: Math.round(b0.danger.score) } : null };
        }
      }
      // ---- 振り返り用の記録(リーチなしでも、相手がテンパイ(ダマテン)していたら記録する。後から分かる情報) ----
      try {
        const A = MJ.AI;
        const threats = others.map((q) => {
          const ct = MJ.toCounts(q.hand), f = q.melds.length;
          const tp = MJ.shanten(ct, f) === 0;
          return { q, tp, waits: tp ? MJ.waits(ct, f) : [] };
        }).filter((x) => x.q.riichi || x.tp);
        const vis = A.visible(this, p);
        const score = (t) => threats.reduce((sum, x) => sum + A.danger1(this, vis, t, x.q, A.safeSet(this, x.q), 2).score, 0);
        const worstTag = (t) => { let w = null; threats.forEach((x) => { const d = A.danger1(this, vis, t, x.q, A.safeSet(this, x.q), 2); if (!w || d.score > w.score) w = d; }); return w; };
        const types = [...new Set(p.hand.map((h) => h.t))];
        let safest = null;
        if (threats.length) {
          types.filter((t) => t !== tile.t).forEach((t) => { const sc = score(t); if (!safest || sc < safest.score) safest = { t, score: Math.round(sc) }; });
          if (safest) safest.tag = worstTag(safest.t).tag;
        }
        const c0 = MJ.toCounts(p.hand), f0 = p.melds.length;
        let best = 99;
        types.forEach((t) => { c0[t]--; best = Math.min(best, MJ.shanten(c0, f0)); c0[t]++; });
        c0[tile.t]--;
        const shAfter = MJ.shanten(c0, f0);
        const wt = threats.length ? worstTag(tile.t) : null;
        this.humanLog.push({
          t: tile.t, live: this.live.length, turn: this.humanLog.length + 1,
          threats: threats.map((x) => ({ name: x.q.name, riichi: !!x.q.riichi, waits: x.waits.slice(), hit: x.waits.includes(tile.t) })),
          pub, tag: wt ? wt.tag : '', score: wt ? Math.round(score(tile.t)) : 0, safest, shAfter, shBest: best, worse: shAfter > best,
        });
      } catch (e) { /* 記録に失敗しても対局は続ける */ }
    }

    /* ---------- 他家の反応 ---------- */
    reactOptions(q, p, tile, robbing) {
      const o = { tile, from: p.seat, ron: null, ronBlock: null, pon: false, kan: false, chi: [] };
      const f = q.melds.length;
      const c = MJ.toCounts(q.hand);
      const t = tile.t;
      // ロン
      c[t]++;
      if (MJ.shanten(c, f) === -1) {
        const res = MJ.evaluate(this.buildCtx(q, tile, false));
        if (!res) o.ronBlock = 'noyaku';
        else if (this.isFuriten(q)) { o.ronBlock = 'furiten'; o.ronRes = res; }
        else o.ron = res;
      }
      c[t]--;
      if (robbing) { o.chankan = true; return o; } // 加カンの牌は ロンだけ
      if (q.riichi || this.live.length === 0) return o;
      const canDiscardAfter = (removeTypes, forbid) => {
        const cc = c.slice();
        for (const r of removeTypes) cc[r]--;
        return cc.some((n, i) => n > 0 && !forbid.includes(i));
      };
      if (c[t] >= 2 && canDiscardAfter([t, t], [t])) o.pon = true;
      if (c[t] >= 3 && this.kans < 4) o.kan = true;
      if (q.seat === (p.seat + 1) % 4 && t < 27) {
        const n = t % 9;
        const tryUse = (a, b, forbidExtra) => {
          if (a < 0 || b < 0) return;
          if (Math.floor(a / 9) !== Math.floor(t / 9) || Math.floor(b / 9) !== Math.floor(t / 9)) return;
          if (a >= 27 || b >= 27) return;
          if (c[a] < 1 || c[b] < 1) return;
          const forbid = [t].concat(forbidExtra);
          if (!canDiscardAfter([a, b], forbid)) return;
          o.chi.push({ use: [a, b], forbid });
        };
        if (n >= 2) tryUse(t - 2, t - 1, n - 3 >= 0 ? [t - 3] : []);
        if (n >= 1 && n <= 7) tryUse(t - 1, t + 1, []);
        if (n <= 6) tryUse(t + 1, t + 2, n + 3 <= 8 ? [t + 3] : []);
      }
      return o;
    }

    /* 牌が捨てられたあとの、ロン・ポン・チー・カンの判断。そのあいだは reacting(捨て牌のひとことは、終わるまで待つ) */
    async reactions(p, tile) {
      this.reacting = true;
      try { return await this._reactions(p, tile); } finally { this.reacting = false; }
    }
    async _reactions(p, tile) {
      const decs = [];
      for (let k = 1; k <= 3; k++) {
        const q = this.players[(p.seat + k) % 4];
        const o = this.reactOptions(q, p, tile);
        const any = o.ron || o.pon || o.kan || o.chi.length || o.ronBlock;
        const actionable = o.ron || o.pon || o.kan || o.chi.length;
        if (!any) continue;
        let d;
        if (q.isHuman && (actionable || o.ronBlock)) d = await this.ui.askReact(this, q, o);
        else if (q.isHuman) d = { act: 'pass' };
        else { if (this.ui) await sleep(0); d = MJ.AI.chooseReact(this, q, o); }
        if (this.stopped) return { type: 'none' };
        if ((o.ron && d.act !== 'ron') || o.ronBlock === 'noyaku') { q.tempFuriten = true; if (q.riichi) q.riichiFuriten = true; } // 当たり牌を見逃した(役がなくて上がれない場合も)ら、次に自分が打つまでフリテン
        decs.push({ q, d, o });
      }
      const rons = decs.filter((x) => x.d.act === 'ron');
      if (rons.length >= 3 && MJ.RULES.doubleRon && MJ.RULES.sanchahou) return { type: 'ron', result: await this.abortDraw('三家和') }; // 3人が同時にロン: 流局(親は連荘)
      if (rons.length) { const rq = rons.map((x) => x.q); return { type: 'ron', result: await this.winRon(p, tile, MJ.RULES.doubleRon ? rq : [rq[0]]) }; }

      // リーチ成立
      if (p.riichiPending) {
        p.riichiPending = false;
        p.riichi = true;
        p.riichiSeq = this.lastDiscard.d.seq;
        p.ippatsu = true;
        p.score -= 1000;
        this.kyotaku++;
        this.sync();
        if (MJ.RULES.suchaRiichi && this.players.every((q) => q.riichi)) return { type: 'ron', result: await this.abortDraw('四家立直') }; // 4人全員がリーチ: 流局(親は連荘)
      }
      if (MJ.RULES.suukaikan && this.kans >= 4 && new Set(this.kanSeats || []).size > 1) return { type: 'ron', result: await this.abortDraw('四槓散了') }; // 4回目のカンが 別々の人で、そのあとの打牌も ロンされなかった: 流局(親は連荘)。 1人で4回カンしたときは 続ける(四槓子)
      const callers = decs.filter((x) => ['pon', 'kan', 'chi'].includes(x.d.act));
      callers.sort((a, b) => (a.d.act === 'chi' ? 1 : 0) - (b.d.act === 'chi' ? 1 : 0));
      if (callers.length) {
        const { q, d, o } = callers[0];
        await this.doCall(q, p, tile, d, o);
        return { type: 'call', caller: q, kind: d.act === 'kan' ? 'kan' : d.act };
      }
      return { type: 'none' };
    }

    async doCall(q, p, tile, d, o) {
      const t = tile.t;
      let kind = d.act, use;
      const take = (type, n) => {
        const out = [];
        // 赤ドラは手元に残さず副露に使う(点数が見えるため)
        const cand = q.hand.filter((h) => h.t === type).sort((a, b) => (b.red ? 1 : 0) - (a.red ? 1 : 0));
        for (let i = 0; i < n; i++) { const h = cand[i]; q.hand.splice(q.hand.indexOf(h), 1); out.push(h); }
        return out;
      };
      let meld;
      if (kind === 'pon') {
        const ts = take(t, 2);
        meld = { kind: 'pon', t, tiles: ts.concat([tile]), from: p.seat, called: tile };
        q.kuikae = MJ.RULES.kuikae ? [] : [t];
      } else if (kind === 'kan') {
        const ts = take(t, 3);
        meld = { kind: 'minkan', t, tiles: ts.concat([tile]), from: p.seat, called: tile };
        this.kans++; (this.kanSeats || (this.kanSeats = [])).push(q.seat);
      } else {
        use = d.use;
        const opt = o.chi.find((x) => x.use[0] === use[0] && x.use[1] === use[1]);
        const ts = take(use[0], 1).concat(take(use[1], 1));
        meld = { kind: 'chi', t: Math.min(use[0], use[1], t), tiles: ts.concat([tile]), from: p.seat, called: tile };
        q.kuikae = MJ.RULES.kuikae ? [] : (opt ? opt.forbid : [t]);
      }
      this.lastDiscard.d.called = true;
      meld.live = this.live.length; // 鳴いたときの、山の残り(成績の「鳴き」で、後半のテンパイ狙いの鳴きを見分ける)
      q.melds.push(meld);
      if (this.ui && MJ.Banter && MJ.Banter.ippatsuCalled) MJ.Banter.ippatsuCalled(this, q); // あなたの ポン・チーで、リーチ者の一発が 消えたとき(消す前に呼ぶ)
      for (const x of this.players) x.ippatsu = false;
      q.drawn = null;
      this.sortHand(q);
      this.sync();
      await this.banner(q, kind === 'pon' ? 'ポン' : kind === 'chi' ? 'チー' : 'カン');
      if (this.ui && MJ.Banter) MJ.Banter.call(this, q, p);
      if (kind === 'kan') { /* 嶺上牌は playHand 側で引く */ }
    }

    /* ---------- 和了 ---------- */
    handView(p, winTile, tsumo) {
      const concealed = p.hand.filter((h) => !(tsumo && h === p.drawn)).slice().sort((a, b) => a.t - b.t || a.id - b.id);
      return { concealed, melds: p.melds.map((m) => ({ kind: m.kind, t: m.t, tiles: m.tiles.slice() })), flowers: (p.flowers || []).slice(), winTile };
    }

    async preWin(p, tsumo, res, cb) { // 「ロン!」「ツモ!」と言うより先に、決めゼリフのカットイン(画面側にあるときだけ)。 逆転の上がり(cb)は、自分でも出る。 逆転のカットインを出したときは true
      if (this.ui && this.ui.preWin && !this.fast && (!p.isHuman || cb)) { try { return !!(await this.ui.preWin(this, p, tsumo, res, cb)); } catch (e) { /* ignore */ } }
      return false;
    }
    comebackOf(seat, delta) { // 最終局で、この上がりで、1位が入れ替わるか(上がる前は誰かが上で、上がったあとは単独1位)
      if (!this.isOras() || !delta) return false;
      const s = this.players.map((q) => q.score), a = s.map((v, i) => v + delta[i]);
      return s.some((v, j) => j !== seat && v > s[seat]) && a.every((v, j) => j === seat || v < a[seat]);
    }
    tsumoDelta(p, res) { // ツモの点の動き(まだ動かさない)
      const delta = [0, 0, 0, 0], pay = MJ.payments(res, p.seat === this.dealer, true, this.honba);
      if (p.seat === this.dealer) { for (const q of this.players) if (q !== p) { delta[q.seat] -= pay.each; delta[p.seat] += pay.each; } }
      else { for (const q of this.players) { if (q === p) continue; const v = q.seat === this.dealer ? pay.fromDealer : pay.fromOther; delta[q.seat] -= v; delta[p.seat] += v; } }
      delta[p.seat] += this.kyotaku * 1000;
      return { delta, pay };
    }

    /* 結果の画面の 下ごしらえを、「ツモ」「ロン」の札が出ている間から 始める(専用機だけ。 点数などは まだ動かさない) */
    resPre(list, from, delta) {
      if (this.fast || !this.ui || !this.ui.resPre) return;
      try {
        this.ui.resPre(this, list.map((x, i) => ({ winner: x.q, loser: from, res: x.res, tsumo: !!x.tsumo, pay: MJ.payments(x.res, x.q.seat === this.dealer, !!x.tsumo, i ? 0 : this.honba), view: this.handView(x.q, x.tile, !!x.tsumo), winTile: x.tile,
          ura: x.q.riichi ? this.uraAll.slice(0, this.doraInd.length) : [], kyotaku: i ? 0 : this.kyotaku, honba: i ? 0 : this.honba })), delta);
      } catch (e) { /* ignore */ }
    }

    async winTsumo(p, res, rinshan) {
      const { delta, pay } = this.tsumoDelta(p, res), cb = !this.fast && this.comebackOf(p.seat, delta);
      const gy = await this.preWin(p, true, res, cb);
      if (!gy) { if (!(this.ui && this.ui.winFxOn && this.ui.winFxOn() && !this.fast)) this.speak(p, 'win', true); } // 派手な演出では、決めゼリフはカットインの中に出す
      this.sync();
      this.resPre([{ q: p, res, tile: p.drawn, tsumo: true }], null, delta);
      await this.banner(p, 'ツモ'); // 逆転のカットインのあとも、ふつうの「ツモ」の文字を出す(カットインに札がないので)
      const win = { winner: p, loser: null, res, tsumo: true, pay, view: this.handView(p, p.drawn, true), winTile: p.drawn,
        ura: p.riichi ? this.uraAll.slice(0, this.doraInd.length) : [], kyotaku: this.kyotaku, honba: this.honba };
      this.kyotaku = 0;
      return this.finishWin([win], delta);
    }

    async winRon(from, tile, winners) {
      const delta = [0, 0, 0, 0];
      const wins = [];
      let first = true;
      const fxOn = !!(this.ui && this.ui.winFxOn && this.ui.winFxOn() && !this.fast); // 派手な演出では、決めゼリフはカットインの中に出す
      let cbq = null, gy = false; // 逆転(最終局で1位が入れ替わる)になる上がり手
      if (!this.fast && this.isOras()) { try { const dl = [0, 0, 0, 0]; let f1 = true; for (const q of winners) { const pr = MJ.payments(MJ.evaluate(this.buildCtx(q, tile, false)), q.seat === this.dealer, false, f1 ? this.honba : 0); dl[from.seat] -= pr.ron; dl[q.seat] += pr.ron; if (f1) dl[q.seat] += this.kyotaku * 1000; f1 = false; } cbq = winners.find((q) => this.comebackOf(q.seat, dl)) || null; } catch (e) { cbq = null; } }
      for (const q of winners) {
        if (first) { try { const t0 = cbq || q; gy = await this.preWin(t0, false, MJ.evaluate(this.buildCtx(t0, tile, false)), !!cbq); } catch (e) { /* ignore */ } }
        if (!fxOn && !(gy && first)) this.speak(q, 'win');
        this.sync();
        if (first) { try { const pd = [0, 0, 0, 0], L = winners.map((x, i) => { const r = MJ.evaluate(this.buildCtx(x, tile, false)), v = MJ.payments(r, x.seat === this.dealer, false, i ? 0 : this.honba).ron; pd[from.seat] -= v; pd[x.seat] += v + (i ? 0 : this.kyotaku * 1000); return { q: x, res: r, tile }; }); this.resPre(L, from, pd); } catch (e) { /* ignore */ } }
        if (first || !fxOn) await this.banner(q, 'ロン', fxOn ? { all: winners } : undefined); // ダブロンの演出は、1回にまとめる
        const res = MJ.evaluate(this.buildCtx(q, tile, false));
        const pay = MJ.payments(res, q.seat === this.dealer, false, first ? this.honba : 0);
        delta[from.seat] -= pay.ron; delta[q.seat] += pay.ron;
        const w = { winner: q, loser: from, res, tsumo: false, pay, view: this.handView(q, tile, false), winTile: tile,
          ura: q.riichi ? this.uraAll.slice(0, this.doraInd.length) : [], kyotaku: first ? this.kyotaku : 0, honba: first ? this.honba : 0 };
        if (first) { delta[q.seat] += this.kyotaku * 1000; this.kyotaku = 0; }
        first = false;
        wins.push(w);
      }
      if (!from.isHuman) this.speak(from, 'lose');
      const robbed = this.robbing === tile; // 加カンした牌を ロンされた(捨て牌ではない)
      const review = !robbed && from.isHuman && this.humanReview && this.humanReview.t === tile.t ? this.humanReview : null;
      let loseReview = null;
      if (from.isHuman) {
        const w0 = wins[0];
        let dg = null;
        try { dg = MJ.AI.danger1(this, MJ.AI.visible(this, from), tile.t, w0.winner, MJ.AI.safeSet(this, w0.winner), 2); } catch (e) { dg = null; }
        loseReview = {
          chankan: robbed, t: tile.t, tile, danger: review ? review.danger : dg, safer: review ? review.safer : [], log: (this.humanLog || []).slice(),
          dora: this.doraInd.some((d) => MJ.doraOf(d.t) === tile.t), red: !!tile.red,
          winners: wins.map((w) => ({ name: w.winner.name, wait: w.res.wait, kind: w.res.kind, riichi: w.winner.riichi, dealer: w.winner.seat === this.dealer, han: w.res.han, yaku: w.res.yaku.map((y) => y.n), melds: w.winner.melds.map((m) => ({ kind: m.kind, t: m.t })), river: w.winner.discards.map((d) => d.tile.t), yakuhai: MJ.AI.isYakuhaiFor(this, w.winner, tile.t) })),
        };
      }
      return this.finishWin(wins, delta, { review, loseReview });
    }

    async finishWin(wins, delta, extra = {}) {
      // CPUが上がったら、手牌を「ダッ」と倒して見せる(少し間をおいて、そのあと 裏ドラ・結果の画面へ)
      if (this.ui && this.ui.winReveal && !this.fast && wins.some((w) => !w.winner.isHuman)) { try { await this.ui.winReveal(this, wins, delta); } catch (e) { /* ignore */ } }
      // 裏ドラの権利がある人(リーチ者)が上がったら、結果の画面の前に、裏ドラを見せるアニメ(画面側にあるときだけ)
      if (this.ui && this.ui.uraReveal && !this.fast && MJ.RULES.ura && this.uraAll && this.doraInd && wins.some((w) => w.winner.riichi)) { try { await this.ui.uraReveal(this, wins); } catch (e) { /* ignore */ } }
      if (this.ui && this.ui.resReady && !this.fast) { try { await this.ui.resReady(this, wins, delta); } catch (e) { /* ignore */ } } // 結果の画面の 文字と絵を、画面を止めずに 先に作る(専用機だけ)
      wins.forEach((w) => { this.winCnt[w.winner.seat]++; });
      const before = this.players.map((p) => p.score);
      this.players.forEach((p, i) => { p.score += delta[i]; });
      { let mi = 0; delta.forEach((d, i) => { if (d < delta[mi]) mi = i; }); this.lastLoser = delta[mi] < 0 ? this.players[mi] : null; } // いちばん点を取られた人(セリフで名前を呼ぶ相手に使う)
      const result = Object.assign({ type: 'win', wins, delta, before, after: this.players.map((p) => p.score), tsumo: wins[0].tsumo, comeback: this.cbResult || null }, extra); this.cbResult = null;
      return this.ui ? this.ui.showResult(this, result).then(() => result) : result;
    }

    /* ---------- 流局 ---------- */
    async abortDraw(reason) { // 途中流局(三家和など): 点数の移動なし・親は連荘
      const before = this.players.map((p) => p.score);
      const result = { type: 'draw', abort: reason, delta: [0, 0, 0, 0], before, after: before.slice(), tenpai: [false, false, false, false], dealerTenpai: true, hands: this.players.map((p) => this.handView(p, null, false)) };
      if (this.ui) await this.ui.showResult(this, result);
      return result;
    }
    async exhaustive() {
      const tenpai = this.players.map((p) => MJ.shanten(MJ.toCounts(p.hand), p.melds.length) === 0);
      const n = tenpai.filter(Boolean).length;
      const delta = [0, 0, 0, 0];
      if (n > 0 && n < 4) {
        this.players.forEach((p, i) => { delta[i] = tenpai[i] ? 3000 / n : -3000 / (4 - n); });
      }
      const before = this.players.map((p) => p.score);
      this.players.forEach((p, i) => { p.score += delta[i]; });
      const result = { type: 'draw', delta, before, after: this.players.map((p) => p.score), tenpai, dealerTenpai: tenpai[this.dealer],
        hands: this.players.map((p) => this.handView(p, null, false)),
        drawReview: this.players.some((p) => p.isHuman) ? { log: (this.humanLog || []).slice(), tenpai: tenpai.slice(), names: this.players.map((p) => p.name), waits: this.players.map((p) => (MJ.shanten(MJ.toCounts(p.hand), p.melds.length) === 0 ? MJ.waits(MJ.toCounts(p.hand), p.melds.length) : [])) } : null };
      if (this.ui) await this.ui.showResult(this, result);
      return result;
    }
  };
})(typeof window !== 'undefined' ? window : globalThis);
