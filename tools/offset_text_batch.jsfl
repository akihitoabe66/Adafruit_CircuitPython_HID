// =====================================================================
//  表示枠オフセット バッチ処理（Animate 用 JSFL）
//  BO TBMincho の font.swf を使うテキスト枠を、文字がズレる分だけ、あらかじめ下にずらす
// =====================================================================
//
//  使い方（Animate で）
//    1. Animate を起動する（FLA は開かなくてよい）
//    2. メニュー「コマンド」→「コマンドを実行」→ このファイルを選ぶ
//    3. フォルダを 3 つ、順に選ぶ
//         ① 元の FLA のフォルダ（サブフォルダも対象）
//         ② ずらした FLA を保存するフォルダ（元とは別の、空のフォルダ）
//         ③ SWF を出力するフォルダ（別の、空のフォルダ）
//    4. 最初は「テスト実行」で、ログだけを確認する → 問題なければ「本番」で実行
//    5. 本番では、1 回の実行で、次の 2 つが、同時に完了します
//         ・ずらした FLA が、②に保存される
//         ・その FLA をパブリッシュした SWF が、③に出力される
//       ②と③は、元と同じサブフォルダ構成になります
//       ※ SWF を出力しない（FLA だけ作る）場合は、PUBLISH_SWF を false にする
//
//  安全のしくみ
//    ・元の FLA は、一切上書きしません（変更は、出力先のコピーにだけ保存）
//    ・テスト実行では、何も保存しません。ログ（_offset_log.txt）だけを出力先に書きます
//    ・同じ FLA に 2 回かけると、2 回ずれます。必ず、元のフォルダから、出力先へ作ります
//
//  ずらす量の考え方
//    Animate の書き出す font.swf は、Ascent が 16384、CS5.5 は 20580 です。
//    差は 4196 / 20480 = 約 0.205em。 → 文字サイズ × 0.205 だけ、枠を下げます。
//    複数行は、行間も、1 行あたり 約 0.478em 足りません。 → 行間（lineSpacing）を足します。
//
//  ※ Animate の画面上では、ずらした分、逆にずれて見えます（OTF は正しく表示されるため）。
//    確認は、書き出した SWF を、ゲームで表示して行ってください。
// =====================================================================

// ---------------- 設定（必要ならここを書き換える） ----------------
var FONT_MATCH   = "MenuFont_01";    // フォント名にこの文字を含むテキストを対象にする
var ASC_DIFF     = 0.2049;           // 1 行目を下げる量（em）  (20580-16384)/20480
var LEAD_DIFF    = 0.4777;           // 行間に足す量（em）      (29280-19496)/20480
var FIX_LEADING  = true;             // 複数行のテキストの行間も補正する
var PUBLISH_SWF  = true;             // true: 保存したコピーをパブリッシュして、SWF を別フォルダに出力する / false: FLA だけ作る
var LOG_NAME     = "_offset_log.txt";
// ------------------------------------------------------------------

var log = [];
var stat = { files: 0, texts: 0, shifted: 0, multi: 0, errors: 0, published: 0 };

function L(s) { log.push(s); }

function fmt(n) { return Math.round(n * 100) / 100; }

// 1 つのテキスト要素を処理する
function procText(el, where, dry) {
    var runs = el.textRuns, i, size = null, hit = false, sizes = {};
    for (i = 0; i < runs.length; i++) {
        var a = runs[i].textAttrs;
        if (a && a.face && String(a.face).indexOf(FONT_MATCH) >= 0) {
            hit = true;
            sizes[a.size] = true;
            if (size === null || a.size > size) { size = a.size; }
        }
    }
    if (!hit) { return; }
    stat.texts++;
    var n = 0, k; for (k in sizes) { n++; }
    var oldY = el.y;
    var add = size * ASC_DIFF;
    var txt = "";
    try { txt = String(el.getTextString()).replace(/[\r\n]+/g, " / ").substr(0, 24); } catch (e) {}
    var msg = where + " | \"" + txt + "\" | size=" + size + " | y " + fmt(oldY) + " -> " + fmt(oldY + add);
    if (n > 1) { msg += " | 注意: 複数のサイズが混在(最大サイズ基準)"; }
    var multi = (el.lineType && String(el.lineType).indexOf("multiline") === 0);
    if (multi) {
        stat.multi++;
        msg += " | 複数行";
        if (FIX_LEADING) {
            var cur = el.getTextAttr("lineSpacing");
            if (typeof cur !== "number") { cur = 0; msg += "(行間が混在/不明: 0 とみなす)"; }
            var nxt = Math.round(cur + size * LEAD_DIFF);
            msg += " lineSpacing " + cur + " -> " + nxt + " | 枠の高さを要確認";
            if (!dry) { el.setTextAttr("lineSpacing", nxt); }
        }
    }
    if (!dry) { el.y = oldY + add; }
    stat.shifted++;
    L(msg);
}

// タイムライン 1 つを処理する（キーフレームの要素だけ。トゥイーンの区間は重複して数えない）
function procTimeline(tl, where, dry) {
    var layers = tl.layers, li, fi, ei;
    for (li = 0; li < layers.length; li++) {
        var layer = layers[li];
        if (layer.layerType === "folder") { continue; }
        var wasLocked = layer.locked;
        if (!dry) { layer.locked = false; }
        var frames = layer.frames;
        for (fi = 0; fi < frames.length; fi++) {
            var fr = frames[fi];
            if (fr.startFrame !== fi) { continue; }
            var els = fr.elements;
            for (ei = 0; ei < els.length; ei++) {
                if (els[ei].elementType === "text") {
                    try { procText(els[ei], where + " / " + layer.name + " / f" + (fi + 1), dry); }
                    catch (e) { stat.errors++; L("ERROR " + where + " / " + layer.name + ": " + e); }
                }
            }
        }
        if (!dry) { layer.locked = wasLocked; }
    }
}

// パブリッシュ設定から、SWF の出力先を調べる（危険な設定なら、パブリッシュしない）
function publishInfo(doc, baseName) {
    var xml = "";
    try { xml = String(doc.exportPublishProfileString()); } catch (e) { return { ok: false, why: "パブリッシュ設定を読めません" }; }
    var fl = xml.match(/<flash>([^<]*)<\/flash>/);
    if (fl && fl[1] === "0") { return { ok: false, why: "パブリッシュ設定で SWF が OFF です" }; }
    var d = xml.match(/<flashDefaultName>([^<]*)<\/flashDefaultName>/);
    var n = xml.match(/<flashFileName>([^<]*)<\/flashFileName>/);
    var target = (d && d[1] === "1") || !n ? baseName.replace(/\.fla$/i, "") + ".swf" : n[1];
    // 絶対パス、または、上の階層（..）への出力は、元の場所を上書きするおそれがあるため、パブリッシュしない
    if (/^[A-Za-z]:/.test(target) || /^[\\\/]/.test(target) || /\.\./.test(target)) {
        return { ok: false, why: "出力先が絶対パスまたは上の階層です: " + target, target: target };
    }
    return { ok: true, target: target };
}

// パブリッシュで出来た SWF（FLA コピーの隣）を、SWF 用のフォルダに移す
function moveSwf(outURI, target, swfDirURI) {
    var folder = outURI.replace(/\/[^\/]*$/, "");
    var t = target.replace(/\\/g, "/");
    var src = folder + "/" + t, dst = swfDirURI + "/" + t.replace(/^.*\//, "");
    if (!FLfile.exists(src)) { return { ok: false, why: "出来たはずの SWF が見つかりません: " + src }; }
    if (FLfile.exists(dst)) { FLfile.remove(dst); }
    FLfile.copy(src, dst);
    if (!FLfile.exists(dst) || FLfile.getSize(dst) !== FLfile.getSize(src)) { return { ok: false, why: "SWF のコピーに失敗しました: " + dst }; }
    FLfile.remove(src);                 // FLA 側のフォルダには残さない
    return { ok: true, dst: dst };
}

// FLA 1 個を処理する
function procFile(inURI, outURI, swfDirURI, rel, dry) {
    var doc = fl.openDocument(inURI);
    if (!doc) { stat.errors++; L("ERROR 開けません: " + rel); return; }
    stat.files++;
    L("=== " + rel);
    var i;
    for (i = 0; i < doc.timelines.length; i++) {
        procTimeline(doc.timelines[i], "シーン" + (i + 1), dry);
    }
    var items = doc.library.items;
    for (i = 0; i < items.length; i++) {
        var it = items[i];
        if (it.itemType !== "movie clip" && it.itemType !== "graphic" && it.itemType !== "button") { continue; }
        try {
            doc.library.editItem(it.name);
            procTimeline(doc.getTimeline(), "[" + it.name + "]", dry);
            doc.exitEditMode();
        } catch (e) { stat.errors++; L("ERROR シンボル " + it.name + ": " + e); try { doc.exitEditMode(); } catch (e2) {} }
    }
    var baseName = rel.replace(/^.*\//, "");
    if (dry) {
        var pi = publishInfo(doc, baseName);
        if (PUBLISH_SWF) { L("  SWF: " + (pi.ok ? "OK → SWF 用フォルダの同じ階層に " + pi.target.replace(/\\/g, "/").replace(/^.*\//, "") : "出力しません（" + pi.why + "）")); }
    } else {
        if (typeof doc.saveAsCopy === "function") { doc.saveAsCopy(outURI); }
        else { fl.saveDocument(doc, outURI); }
    }
    fl.closeDocument(doc, false);     // 元のファイルは保存せずに閉じる
    if (!dry && PUBLISH_SWF) {
        // 出力先に保存したコピーを開き直して、パブリッシュし、出来た SWF を SWF 用フォルダへ移す
        var cp = fl.openDocument(outURI);
        if (!cp) { stat.errors++; L("  ERROR コピーを開けません: " + rel); return; }
        var pc = publishInfo(cp, baseName);
        if (pc.ok) {
            cp.publish();
            fl.closeDocument(cp, false);
            var mv = moveSwf(outURI, pc.target, swfDirURI);
            if (mv.ok) { stat.published++; L("  SWF 出力: " + mv.dst); } else { stat.errors++; L("  ERROR " + mv.why); }
            return;
        }
        else { stat.errors++; L("  パブリッシュしませんでした: " + pc.why); }
        fl.closeDocument(cp, false);
    }
}

// フォルダを、サブフォルダも含めて処理する
function walk(inURI, outURI, swfURI, rel, dry) {
    if (!dry && !FLfile.exists(outURI)) { FLfile.createFolder(outURI); }
    if (!dry && PUBLISH_SWF && !FLfile.exists(swfURI)) { FLfile.createFolder(swfURI); }
    var files = FLfile.listFolder(inURI + "/*.fla", "files"), i;
    for (i = 0; i < files.length; i++) {
        try { procFile(inURI + "/" + files[i], outURI + "/" + files[i], swfURI, rel + files[i], dry); }
        catch (e) { stat.errors++; L("ERROR " + rel + files[i] + ": " + e); }
    }
    var dirs = FLfile.listFolder(inURI, "directories");
    for (i = 0; i < dirs.length; i++) {
        walk(inURI + "/" + dirs[i], outURI + "/" + dirs[i], swfURI + "/" + dirs[i], rel + dirs[i] + "/", dry);
    }
}

function main() {
    var inURI = fl.browseForFolderURL("元の FLA のフォルダを選んでください");
    if (!inURI) { return; }
    var outURI = fl.browseForFolderURL("ずらした FLA を保存するフォルダを選んでください（元とは別の、空のフォルダ）");
    if (!outURI) { return; }
    if (inURI === outURI) { alert("元と出力先が同じです。別のフォルダを選んでください。"); return; }
    var swfURI = "";
    if (PUBLISH_SWF) {
        swfURI = fl.browseForFolderURL("SWF を出力するフォルダを選んでください（別の、空のフォルダ）");
        if (!swfURI) { return; }
        if (swfURI === inURI || swfURI === outURI) { alert("SWF の出力先は、元の FLA のフォルダとも、FLA の保存先とも、別のフォルダにしてください。"); return; }
    }
    var dry = confirm("テスト実行（何も保存せず、ログだけ出す）にしますか？\n\nOK = テスト実行\nキャンセル = 本番（出力先に保存）");
    log = []; stat = { files: 0, texts: 0, shifted: 0, multi: 0, errors: 0, published: 0 };
    L("モード: " + (dry ? "テスト実行" : "本番") + " / 対象フォント: " + FONT_MATCH + " / 下げる量: size x " + ASC_DIFF + " / 行間: size x " + LEAD_DIFF);
    walk(inURI, outURI, swfURI, "", dry);
    L("");
    L("FLA: " + stat.files + " 個 / 対象テキスト: " + stat.shifted + " 個 / うち複数行: " + stat.multi + " 個 / SWF 出力: " + stat.published + " 個 / エラー: " + stat.errors + " 件");
    if (!FLfile.exists(outURI)) { FLfile.createFolder(outURI); }
    FLfile.write(outURI + "/" + LOG_NAME, log.join("\n"));
    alert((dry ? "テスト実行が終わりました。\n" : "処理が終わりました。\n") +
          "FLA: " + stat.files + " 個\n対象テキスト: " + stat.shifted + " 個\nSWF 出力: " + stat.published + " 個\nエラー: " + stat.errors + " 件\n\nログ: FLA の保存先フォルダの " + LOG_NAME);
}

main();
