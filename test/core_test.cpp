#include "../src/core.h"

#include <ctime>
#include <fstream>
#include <iterator>

using namespace v2ad;
static int failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("NG line %d: %s\n", __LINE__, #c); failed++; } } while (0)

static const char* SAMPLE =
    "\xEF\xBB\xBF[project]\r\nversion=2012400\r\nfile=D:\\their\\a.aup2\r\n"
    "[scene.0]\r\nscene=0\r\nname=Root\r\nvideo.rate=30\r\nvideo.scale=1\r\n"
    "[layer.0]\r\nlayer=0\r\nname=ignored\r\n"
    "[0]\r\nlayer=0\r\nframe=45,60,99\r\n"
    "[0.0]\r\neffect.name=動画ファイル\r\n再生位置=5.000,0.000,再生範囲,0\r\n再生速度=-100.00\r\nファイル=D:\\their\\a.mp4\r\n"
    "[0.1]\r\neffect.name=すごい光@配布\r\n強さ=0.00,10.00,謎移動,0\r\n画像=D:\\their\\b.png\r\n"
    "[0.2]\r\neffect.name=標準描画\r\nX=0.00,5.00,9.00,直線移動,0\r\n合成モード=通常\r\n"
    "[1]\r\nlayer=2\r\nframe=1800,1900\r\n"
    "[1.0]\r\neffect.name=テキスト\r\nフォント=ない字\r\nテキスト=C:\\not\\a\\file.txt\\n[3]\r\n"
    "[1.1]\r\neffect.name=すごい光@配布\r\n"
    "[1.2]\r\neffect.name=画像ファイル\r\nファイル=\\\\evil\\share\\x.png\r\n表示番号=0,0,再生範囲,0\r\n"
    "[scene.1]\r\nscene=1\r\nname=中\r\nvideo.rate=60\r\nvideo.scale=1\r\n"
    "[2]\r\nlayer=0\r\nframe=60,90\r\n[2.0]\r\neffect.name=音声ファイル\r\n再生速度=100.00\r\nファイル=C:\\ok.wav\r\n";

int main(int argc, char** argv) {
    Project p;
    std::string error;
    CHECK(parse(SAMPLE, p, error));
    CHECK(p.objects.size() == 3 && p.objects[0].effects.size() == 3 && p.objects[1].effects.size() == 3);
    CHECK(p.objects[0].end == 99 && p.objects[2].scene == 1);

    Env env;
    env.version = 2010000;
    env.effects = {"動画ファイル", "音声ファイル", "画像ファイル", "標準描画", "テキスト"};
    env.fonts = {"Yu Gothic UI"};
    env.trackModes = {"直線移動"};
    env.itemType = [](const std::string&, const std::string& k) {
        if (k == "ファイル") return ItemType::File;
        if (k == "フォント") return ItemType::Font;
        if (k == "テキスト") return ItemType::Other;
        return ItemType::Unknown;
    };
    env.hasItem = [](const std::string&, const std::string& k) { return k != "合成モード"; };
    int networkTouched = 0;
    env.fileState = [&](const std::string& f) {
        if (isNetworkPath(f)) networkTouched++;
        return f == "C:\\ok.wav" ? FileState::Exists : FileState::Missing;
    };
    env.findNearby = [](const std::string& f) { return f == "D:\\their\\a.mp4" ? std::vector<std::string>{"C:\\dl\\a.mp4"} : std::vector<std::string>{}; };
    Report r = diagnose(p, env);

    CHECK(r.effects.size() == 1 && r.effects[0].name == "すごい光@配布" && r.effects[0].count == 2);
    CHECK(r.effects[0].places[0] == "Root / レイヤー1 / 0:01.50");
    CHECK(r.files.size() == 1 && r.files[0].name == "D:\\their\\b.png");
    CHECK(r.movedFiles.size() == 1 && r.movedFiles[0].detail == "C:\\dl\\a.mp4");
    CHECK(chooseCandidate("D:\\x\\bg\\a.png", {"E:\\old\\a.png", "E:\\BG\\a.png"}) == "E:\\BG\\a.png");
    CHECK(chooseCandidate("D:\\x\\a.png", {"E:\\1\\a.png", "E:\\2\\a.png"}).empty());

    // 修復: 変わるのは file= と該当する素材の行だけ
    std::string want = SAMPLE, fixed = repair(SAMPLE, r.movedFiles, "C:\\dl\\new.aup2");
    auto swap = [&](const std::string& a, const std::string& b) { want.replace(want.find(a), a.size(), b); };
    swap("D:\\their\\a.aup2", "C:\\dl\\new.aup2");
    swap("D:\\their\\a.mp4", "C:\\dl\\a.mp4");
    CHECK(fixed == want);
    CHECK(repair("x\n[1.0]\nk=v", {}, "") == "x\n[1.0]\nk=v");
    CHECK(r.fonts.size() == 1 && r.fonts[0].name == "ない字");
    CHECK(r.trackModes.size() == 1 && r.trackModes[0].name == "謎移動");
    CHECK(r.reverse.size() == 1 && r.reverse[0].name == "動画ファイル「a.mp4」");
    CHECK(r.uncheckedFiles.size() == 1 && networkTouched == 0);

    CHECK(r.versions.size() == 1 && r.versions[0].name == "標準描画 の「合成モード」");
    CHECK(banner(r).verdict == Verdict::Stop && banner(Report{}).verdict == Verdict::Ok);

    // 開いた後の突き合わせ: 同じなら欠けなし。オブジェクト・エフェクト・設定・動きの消失は見つける
    CHECK(compareOpened(p, p).lost.empty() && compareOpened(p, p).kept == 3);
    Project q = p;
    q.objects.pop_back();
    q.objects[0].effects.erase(q.objects[0].effects.begin() + 1);
    q.objects[0].effects[1].items[0].value = "0.00";
    q.objects[1].effects[0].items.erase(q.objects[1].effects[0].items.begin());
    Loss loss = compareOpened(p, q);
    CHECK(loss.kept == 2 && loss.lost.size() == 4);
    Project swapped = p;
    for (auto& i : swapped.objects[1].effects[0].items)
        if (i.key == "フォント") i.value = "Yu Gothic UI";
    CHECK(compareOpened(p, swapped).lost.size() == 1);

    // 直しては調べ直す: 直った・残り・新しく・消えた を取り違えない
    History h;
    Progress g = update(h, r);
    CHECK(g.checks == 1 && g.remain == 6 && g.added.empty() && progressText(g).empty());
    CHECK(update(h, r).fixedNow.empty());
    env.fonts.insert("ない字");
    env.trackModes.insert("謎移動");
    Report again = diagnose(p, env);
    g = update(h, again);
    CHECK(g.fixedNow.size() == 2 && g.remain == 4 && g.gone.empty() && g.added.empty());
    CHECK(banner(diagnose(p, env), g).text.find("2 件は直りました") != std::string::npos);
    h = loadHistory(saveHistory({h}))[0];  // 再起動をまたぐ
    Project lostOne = p;
    lostOne.objects.erase(lostOne.objects.begin() + 1);  // エフェクトが足りないまま保存して 1 つ欠けた
    lostOne.objects[0].effects.erase(lostOne.objects[0].effects.begin() + 1);
    Report after = diagnose(lostOne, env);
    g = update(h, after);
    CHECK(g.gone.size() == 3 && g.fixedNow.empty() && g.fixedBefore.size() == 2);
    CHECK(banner(after, g).verdict == Verdict::Caution);
    env.fonts.erase("ない字");
    again = diagnose(p, env);
    g = update(h, again);
    CHECK(g.added.size() == 1 && g.gone.empty());
    CHECK(projectKey("C:\\a\\x_修復2.aup2") == "C:\\a\\x.aup2" && projectKey("C:\\a_修復\\x.aup2") == "C:\\a_修復\\x.aup2");
    CHECK(loadHistory("junk\nI\t1\t1\ta\tb\nP\t1\n").empty());

    // 見逃して「問題なし」と言わない
    auto verdictOf = [&](std::string body) {
        Project x;
        CHECK(parse("[project]\nversion=2010000\n[0]\nframe=0,1\n[0.0]\n" + body, x, error));
        return diagnose(x, env);
    };
    CHECK(banner(verdictOf("effect.name=画像ファイル\nファイル=\\\\nas\\a.png\n")).verdict == Verdict::Caution);
    CHECK(banner(verdictOf("effect.name=画像ファイル\nファイル=\\\\nas\\a.png\n")).text.find("ネットワーク上の素材 1 件") != std::string::npos);
    CHECK(requestText(verdictOf("effect.name=画像ファイル\nファイル=\\\\nas\\a.png\n")).find("nas") != std::string::npos);
    Report in = verdictOf("effect.name=テキスト\nテキスト=<s32,極太,B>桜<s>の<s20>町<s,Yu Gothic UI><@筆,1>夜<@+B>の<@-B><@>\n");
    CHECK(in.fonts.size() == 2 && in.fonts[1].name == "筆" && in.fonts[0].name == "極太" && banner(in).verdict == Verdict::Caution);
    CHECK(banner(verdictOf("effect.name=標準描画\nX=0.0")).verdict == Verdict::Stop && banner(verdictOf("effect.name=標準描画\nX=0.0\n")).verdict == Verdict::Ok);

    // 図形・ワイプは黙って「円」に替わる。画像合成などの画像も素材として見る
    Env sh = env;
    sh.itemType = [](const std::string&, const std::string& k) { return k == "図形の種類" ? ItemType::Shape : k == "画像" ? ItemType::File : ItemType::Unknown; };
    sh.hasShape = [](const std::string& n) { return n == "円"; };
    sh.effects.insert("図形");
    Project fp;
    CHECK(parse("[project]\n[0]\n[0.0]\neffect.name=図形\n図形の種類=謎図形\n画像=C:\\none\\a.png\n[0.1]\neffect.name=図形\n図形の種類=円\n"
                "[0.2]\neffect.name=図形\n図形の種類=C:\\none\\b.svg\n[0.3]\neffect.name=テキスト\nテキスト=<$見出し>あ<$>\n", fp, error));
    Report fr = diagnose(fp, sh);
    CHECK(fr.shapes.size() == 1 && fr.shapes[0].name == "謎図形" && fr.files.size() == 2 && fr.presets.size() == 1 && fr.missing() == 3);
    CHECK(requestText(fr).find("謎図形") != std::string::npos);
    Project circle = fp;
    circle.objects[0].effects[0].items[0].value = "円";
    CHECK(compareOpened(fp, circle).lost.size() == 1);
    // 本体に最初からある動きは、一覧に無くても足りないと言わない
    sh.hostMode = [](const std::string& n) { return n == "新しい移動"; };
    Project mv;
    CHECK(parse("[project]\n[0]\n[0.0]\neffect.name=標準描画\nX=0,1,新しい移動,0\nY=0,1,知らない移動,0\n", mv, error));
    CHECK(diagnose(mv, sh).trackModes.size() == 1);

    // 形式が変わって 1 つも読めないときに「問題なし」と言わない
    Project none;
    CHECK(parse("[project]\nversion=2010000\n[object.0]\nlayer=0\n[object.0.0]\neffect.name=すごい光\n", none, error));
    CHECK(banner(diagnose(none, env)).text.find("読み取れませんでした") != std::string::npos);

    // 名前が同じだけの別物につないで「直った」と言わない
    auto two = [&](std::vector<std::string> found, bool incomplete = false) {
        Env e = env;
        e.folder = "C:\\dl\\";
        e.findNearby = [=](const std::string&) { return found; };
        e.searchIncomplete = [=] { return incomplete; };
        Project x;
        CHECK(parse("[project]\nversion=2010000\nfile=D:\\p\\x.aup2\n[0]\n[0.0]\neffect.name=画像ファイル\nファイル=D:\\p\\桜\\01.png\n"
                    "[1]\n[1.0]\neffect.name=画像ファイル\nファイル=D:\\q\\背景\\01.png\n", x, error));
        return diagnose(x, e);
    };
    Report t = two({"C:\\dl\\other\\01.png"});
    CHECK(t.movedFiles.empty() && t.files.size() == 2);
    t = two({"C:\\dl\\桜\\01.png"});
    CHECK(t.movedFiles.size() == 1 && t.files.size() == 1 && t.movedFiles[0].match == SAME_PLACE && !t.movedFiles[0].guess);
    t = two({"C:\\dl\\z\\背景\\01.png", "C:\\dl\\桜\\01.png"}, true);
    CHECK(t.movedFiles.size() == 2 && !t.movedFiles[0].guess && t.movedFiles[1].guess);
    // 直したあとの調べ直しで、使用中のファイルにもう 1 つをつながない
    Env cherry = env;
    cherry.folder = "C:\\dl\\";
    cherry.findNearby = [](const std::string&) { return std::vector<std::string>{"C:\\dl\\桜\\img\\01.png"}; };
    cherry.fileState = [](const std::string& f) { return f == "C:\\dl\\桜\\img\\01.png" ? FileState::Exists : FileState::Missing; };
    Project half;
    CHECK(parse("[project]\n[0]\n[0.0]\neffect.name=画像ファイル\nファイル=C:\\dl\\桜\\img\\01.png\n"
                "[1]\n[1.0]\neffect.name=画像ファイル\nファイル=D:\\q\\背景\\img\\01.png\n", half, error));
    t = diagnose(half, cherry);
    CHECK(t.movedFiles.empty() && t.files.size() == 1 && !t.files[0].taken.empty() && requestText(t).find("01.png") == std::string::npos);
    // よくあるフォルダ名が 1 つ合うだけなら、要確認
    half.objects.erase(half.objects.begin());
    t = diagnose(half, cherry);
    CHECK(t.movedFiles.size() == 1 && t.movedFiles[0].guess);
    // 共有フォルダに置いた健全な作品を「場所が変わった」と言わない
    Env share = env;
    share.folder = "\\\\nas\\w\\";
    share.findNearby = [](const std::string&) { return std::vector<std::string>{"\\\\nas\\w\\素材\\a.png"}; };
    Project onNas;
    CHECK(parse("[project]\n[0]\n[0.0]\neffect.name=画像ファイル\nファイル=\\\\NAS\\w\\素材\\a.png\n", onNas, error));
    CHECK(banner(diagnose(onNas, share)).verdict == Verdict::Ok);
    // 大文字と小文字だけの違いを「消えた」と言わない
    CHECK(fileKey("D:\\p\\Logo.PNG") == fileKey("C:\\dl\\logo.png"));
    // 別のフォントに自分で替えたら、知らせるのは一度だけ
    History ch;
    Report c1 = verdictOf("effect.name=テキスト\nフォント=ない字2\n"), c2 = verdictOf("effect.name=テキスト\nフォント=Yu Gothic UI\n");
    update(ch, c1);
    CHECK(update(ch, c2).gone.size() == 1);
    ch = loadHistory(saveHistory({ch}))[0];
    Progress calm = update(ch, c2);
    CHECK(calm.gone.empty() && calm.left.size() == 1 && banner(c2, calm).verdict == Verdict::Note);
    // 届いたファイルからやり直して直したら、直ったと言う
    Env withFont = env;
    withFont.fonts.insert("ない字2");
    Project redo;
    CHECK(parse("[project]\n[0]\n[0.0]\neffect.name=テキスト\nフォント=ない字2\n", redo, error));
    Report c3 = diagnose(redo, withFont);
    Progress back = update(ch, c3);
    CHECK(back.left.empty() && back.gone.empty() && back.fixedNow.size() == 1);
    // 足りないまま 1 か所減ったら、その時に知らせる。残りを直したときは、直ったと言う
    Project three, two2;
    std::string head = "[project]\n", obj = "[0]\n[0.0]\neffect.name=テキスト\nフォント=ない字2\n";
    CHECK(parse(head + obj + obj + obj, three, error) && parse(head + obj + obj, two2, error));
    History th;
    Report t3 = diagnose(three, env), t2 = diagnose(two2, env), tf = diagnose(two2, withFont);
    update(th, t3);
    CHECK(update(th, t2).gone.size() == 1);
    Progress done = update(th, tf);
    CHECK(done.gone.empty() && done.fixedNow.size() == 1);
    // ネットワーク上の素材も、届いたフォルダにあればつなげる。推測なら印を付ける
    Env got = env;
    got.findNearby = [](const std::string&) { return std::vector<std::string>{"C:\\dl\\a.png"}; };
    Project nas;
    CHECK(parse("[project]\n[0]\n[0.0]\neffect.name=画像ファイル\nファイル=\\\\nas\\s\\a.png\n", nas, error));
    t = diagnose(nas, got);
    CHECK(t.movedFiles.size() == 1 && t.movedFiles[0].guess && t.uncheckedFiles.empty() && networkTouched == 0);
    // ファイル名だけでつないだものは、再起動しても「要確認」のまま残る
    History gh;
    gh.guesses = {"C:\\dl\\other\\a.png"};
    gh = loadHistory(saveHistory({gh}))[0];
    Env has = env;
    has.fileState = [](const std::string&) { return FileState::Exists; };
    Project linked;
    CHECK(parse("[project]\n[0]\n[0.0]\neffect.name=画像ファイル\nファイル=C:\\dl\\other\\a.png\n", linked, error));
    t = diagnose(linked, has);
    CHECK(banner(t).verdict == Verdict::Ok);
    update(gh, t);
    CHECK(t.guessed.size() == 1 && banner(t).verdict == Verdict::Caution);
    // 直すのは素材の行だけ。同じ文字が文章にあっても触れない
    Finding m;
    m.name = "D:\\a.png", m.detail = "C:\\a.png", m.at = {"画像ファイル\tファイル"};
    CHECK(repair("[0.0]\neffect.name=テキスト\nテキスト=D:\\a.png\n[0.1]\neffect.name=画像ファイル\nファイル=D:\\a.png\n", {m}, "") ==
          "[0.0]\neffect.name=テキスト\nテキスト=D:\\a.png\n[0.1]\neffect.name=画像ファイル\nファイル=C:\\a.png\n");
    // バージョン違いの疑いは、エフェクトごと無くなっても「直った」にしない
    History vh;
    Report v1 = verdictOf("effect.name=標準描画\n合成モード=通常\n");
    update(vh, v1);
    Env without = env;
    without.effects.erase("標準描画");
    Project vp;
    CHECK(parse("[project]\n[0]\n[0.0]\neffect.name=標準描画\n合成モード=通常\n", vp, error));
    Report v2 = diagnose(vp, without);
    CHECK(update(vh, v2).fixedNow.empty());
    // 開いたあと: 素材の指定が空になった、別の動きに変わった
    Project b4, af;
    CHECK(parse("[project]\n[0]\n[0.0]\neffect.name=画像ファイル\nファイル=D:\\a.png\nX=0,1,直線移動,0\n", b4, error));
    CHECK(parse("[project]\n[0]\n[0.0]\neffect.name=画像ファイル\nファイル=\nX=0,1,瞬間移動,0\n", af, error));
    CHECK(compareOpened(b4, af).lost.size() == 2);
    // 大きい作品でも待たせない（足りないものが 4 万種類で、以前は合計 8 秒かかった）
    std::string big = "[project]\n";
    for (int i = 0; i < 40000; i++) {
        std::string s = std::to_string(i);
        big += "[" + s + "]\nlayer=" + s + "\n[" + s + ".0]\neffect.name=画像ファイル\nファイル=D:\\" + s + ".png\n";
    }
    auto start = std::clock();
    Project bp;
    CHECK(parse(big, bp, error));
    Report br = diagnose(bp, env);
    CHECK(br.files.size() == 40000 && repair(big, br.files, "").size() > 0 && compareOpened(bp, bp).kept == 40000);
    CHECK(std::clock() - start < 3 * CLOCKS_PER_SEC);

    // 本物の AviUtl2 2.1.24 が保存した作品。形式が変わったら、新しい版で保存し直して比べる
    if (argc > 1) {
        std::ifstream f(argv[1], std::ios::binary);
        std::string real((std::istreambuf_iterator<char>(f)), {});
        Project rp;
        CHECK(parse(real, rp, error) && !rp.truncated && rp.objects.size() == 4 && rp.version == 2012400);
        for (auto& o : rp.objects)
            for (auto& e : o.effects) CHECK(!e.name.empty() && !e.items.empty());
        CHECK(repair(real, {}, rp.file) == real && compareOpened(rp, rp).lost.empty());
        Project cut;
        CHECK(parse(real.substr(0, real.size() / 2), cut, error) && cut.truncated);
    }

    std::string req = requestText(r);
    CHECK(req.find("すごい光@配布（Root / レイヤー1 / 0:01.50 ほか）") != std::string::npos && req.find("そのままで大丈夫") != std::string::npos);
    CHECK(requestText(Report{}).find("足りない") == std::string::npos);
    CHECK(req.find("b.png") != std::string::npos && req.find("a.mp4") == std::string::npos);
    CHECK(reportText(r).find("本体のバージョンが古い") != std::string::npos);
    CHECK(versionText(2012400) == "2.1.24");

    CHECK(isReverse("100.00,-50.00,直線移動,0") && !isReverse("100.00") && !isReverse("0.00,1.00,移動,-1"));
    Project junk;
    CHECK(!parse("hello", junk, error) && !parse("", junk, error));
    CHECK(parse("[project]\n[0.0]\neffect.name=x\n[\n]\n=\n[0]\nframe=\n", junk, error));

    std::printf(failed ? "FAILED %d\n" : "OK\n", failed);
    return failed != 0;
}
