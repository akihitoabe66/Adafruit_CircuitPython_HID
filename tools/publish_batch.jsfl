// =====================================================================
//  一括パブリッシュ（Animate 用 JSFL）
//  フォルダの中の FLA を、全部パブリッシュして、SWF を出力する
// =====================================================================
//
//  使い方（Animate で）
//    1. Animate を起動する（FLA は開かなくてよい）
//    2. メニュー「コマンド」→「コマンドを実行」→ このファイルを選ぶ
//    3. FLA の入っているフォルダを選ぶ（サブフォルダも対象）
//    4. 最初は「テスト実行」で、SWF の出力先をログで確認する → 問題なければ「本番」
//
//  ・FLA は、一切保存しません（開いて、パブリッシュして、保存せずに閉じます）
//  ・SWF の出力先は、各 FLA のパブリッシュ設定のとおりです
//  ・出力先が、絶対パス（C:\...）や上の階層（..\）の FLA は、パブリッシュしません
//  ・ログ（_publish_log.txt）は、選んだフォルダに出力します
// =====================================================================

var LOG_NAME = "_publish_log.txt";
var log = [];
var stat = { files: 0, published: 0, skipped: 0, errors: 0 };
function L(s) { log.push(s); }

function publishInfo(doc, baseName) {
    var xml = "";
    try { xml = String(doc.exportPublishProfileString()); } catch (e) { return { ok: false, why: "パブリッシュ設定を読めません" }; }
    var fl = xml.match(/<flash>([^<]*)<\/flash>/);
    if (fl && fl[1] === "0") { return { ok: false, why: "パブリッシュ設定で SWF が OFF です" }; }
    var d = xml.match(/<flashDefaultName>([^<]*)<\/flashDefaultName>/);
    var n = xml.match(/<flashFileName>([^<]*)<\/flashFileName>/);
    var target = (d && d[1] === "1") || !n ? baseName.replace(/\.fla$/i, "") + ".swf" : n[1];
    if (/^[A-Za-z]:/.test(target) || /^[\\\/]/.test(target) || /\.\./.test(target)) {
        return { ok: false, why: "出力先が絶対パスまたは上の階層です: " + target, target: target };
    }
    return { ok: true, target: target };
}

function procFile(uri, rel, dry) {
    var doc = fl.openDocument(uri);
    if (!doc) { stat.errors++; L("ERROR 開けません: " + rel); return; }
    stat.files++;
    var info = publishInfo(doc, rel.replace(/^.*\//, ""));
    if (!info.ok) { stat.skipped++; L("SKIP " + rel + " : " + info.why); }
    else if (dry) { L("OK   " + rel + " → " + info.target); }
    else { doc.publish(); stat.published++; L("出力 " + rel + " → " + info.target); }
    fl.closeDocument(doc, false);
}

function walk(uri, rel, dry) {
    var files = FLfile.listFolder(uri + "/*.fla", "files"), i;
    for (i = 0; i < files.length; i++) {
        try { procFile(uri + "/" + files[i], rel + files[i], dry); }
        catch (e) { stat.errors++; L("ERROR " + rel + files[i] + ": " + e); }
    }
    var dirs = FLfile.listFolder(uri, "directories");
    for (i = 0; i < dirs.length; i++) { walk(uri + "/" + dirs[i], rel + dirs[i] + "/", dry); }
}

function main() {
    var uri = fl.browseForFolderURL("パブリッシュする FLA のフォルダを選んでください");
    if (!uri) { return; }
    var dry = confirm("テスト実行（パブリッシュせず、出力先をログに出す）にしますか？\n\nOK = テスト実行\nキャンセル = 本番（パブリッシュする）");
    log = []; stat = { files: 0, published: 0, skipped: 0, errors: 0 };
    L("モード: " + (dry ? "テスト実行" : "本番") + " / " + uri);
    walk(uri, "", dry);
    L("");
    L("FLA: " + stat.files + " 個 / SWF 出力: " + stat.published + " 個 / スキップ: " + stat.skipped + " 個 / エラー: " + stat.errors + " 件");
    FLfile.write(uri + "/" + LOG_NAME, log.join("\n"));
    alert((dry ? "テスト実行が終わりました。\n" : "パブリッシュが終わりました。\n") + "FLA: " + stat.files + " 個\nSWF 出力: " + stat.published + " 個\nスキップ: " + stat.skipped + " 個\nエラー: " + stat.errors + " 件\n\nログ: 選んだフォルダの " + LOG_NAME);
}

main();
