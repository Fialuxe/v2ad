// .aup2 の解析と診断。AviUtl2 にも Windows の画面にも依存しない（テスト可能）。
// 入力された .aup2 は信用しない前提で、読むだけで書き換えない。
#pragma once
#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace v2ad {

#define V2AD_VERSION "0.1.0"  // 上げるときは package.ini も
constexpr const char* PLUGIN_VERSION = V2AD_VERSION;
constexpr long TESTED_HOST = 2012400;  // 動作を確かめた AviUtl2

struct Item { std::string key, value; };
struct Effect { std::string name; std::vector<Item> items; };
struct Object { int scene = 0, layer = 0, start = 0, end = 0; std::vector<Effect> effects; };
struct Scene { std::string name; double rate = 30, scale = 1; };
struct Project {
    long version = 0;
    std::string file;  // 保存時の .aup2 自身の場所
    std::map<int, Scene> scenes;
    std::vector<Object> objects;
    bool truncated = false;  // 途中で切れている疑い
};

enum class ItemType { Unknown, Other, File, Font, Shape };  // Shape: 図形・ワイプの名前か、画像の場所
enum class FileState { Exists, Missing, NotChecked };

// 受け手側の環境。プラグインでは本体の API から、テストでは固定値から作る。
struct Env {
    long version = 0;
    std::string folder;  // 受け取った .aup2 のあるフォルダ
    std::set<std::string> effects, fonts, trackModes;
    std::function<bool(const std::string& name)> hostMode = [](const std::string&) { return false; };  // 本体に最初からある動きか
    std::function<bool(const std::string& name)> hasShape = [](const std::string&) { return true; };  // 図形・ワイプ・場面切り替えの名前があるか
    std::vector<std::string> inputPlugins;
    std::function<ItemType(const std::string& effect, const std::string& key)> itemType;
    // その設定項目が、入っているエフェクトにあるか。無ければバージョン違いを疑う
    std::function<bool(const std::string& effect, const std::string& key)> hasItem;
    std::function<FileState(const std::string& path)> fileState;
    // 見つからない素材と同名のファイルを .aup2 のフォルダ以下で探し、候補をすべて返す。
    std::function<std::vector<std::string>(const std::string& path)> findNearby;
    std::function<bool()> searchIncomplete = [] { return false; };  // 探しきれなかったフォルダがあるか
};

struct Finding {
    std::string name, detail;
    std::string taken;  // 同じ名前のファイルはあるが、別の素材で使われている
    int count = 0;
    std::vector<std::string> places;
    std::set<std::string> at;  // 使っている "エフェクト\t設定"。素材の場所を直すとき、ほかの行に触れないため
    size_t match = 0;          // つなぎ先とパスの末尾が一致した深さ。1 はファイル名だけ
    bool guess = false;        // フォルダの並びが違い、名前が同じだけの別物かもしれない
};
struct Report {
    long projectVersion = 0, hostVersion = 0;
    int objectCount = 0;
    bool truncated = false, unreadable = false, searchIncomplete = false;  // unreadable: オブジェクトを 1 つも読めなかった
    std::vector<Finding> guessed;  // 前にファイル名だけでつないだ素材。update() が入れる
    std::set<std::string> paths;   // 作品の中の素材の場所
    std::vector<Finding> shapes, presets;  // presets: 文字のプリセット。一覧を取れないので、使われていることだけ知らせる
    std::vector<Finding> effects, fonts, files, movedFiles, uncheckedFiles, trackModes, reverse, versions;
    std::vector<std::string> inputPlugins;
    std::map<std::string, int> used;  // 作品の中で使われている数。「直った」と「消えた」を見分けるため
    size_t lossy() const { return effects.size() + trackModes.size(); }  // 開いて保存すると失われる
    size_t missing() const { return lossy() + fonts.size() + shapes.size() + files.size(); }
    size_t look() const { return versions.size() + reverse.size() + uncheckedFiles.size() + guessed.size() + presets.size() + (projectVersion > hostVersion); }
};

inline bool startsWith(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }

inline int toInt(const std::string& s) { return (int)std::strtol(s.c_str(), nullptr, 10); }

inline bool isNumber(const std::string& s) {
    if (s.empty()) return false;
    char* end = nullptr;
    std::strtod(s.c_str(), &end);
    return end == s.c_str() + s.size();
}

inline std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t from = 0;
    for (;;) {
        size_t at = s.find(sep, from);
        out.push_back(s.substr(from, at == std::string::npos ? at : at - from));
        if (at == std::string::npos) return out;
        from = at + 1;
    }
}

inline bool isDrivePath(const std::string& v) {
    return v.size() > 3 && ((v[0] >= 'A' && v[0] <= 'Z') || (v[0] >= 'a' && v[0] <= 'z')) && v[1] == ':' &&
           (v[2] == '\\' || v[2] == '/');
}
inline bool isNetworkPath(const std::string& v) {
    return v.size() > 2 && (v[0] == '\\' || v[0] == '/') && (v[1] == '\\' || v[1] == '/');
}

constexpr size_t MAX_ITEMS = 2000000;  // 壊れたファイルでメモリーを使い切らないため

inline bool parse(const std::string& text, Project& p, std::string& error) {
    enum { None, Head, InScene, InObject, InEffect } state = None;
    int scene = 0;
    bool sawProject = false;
    size_t items = 0;
    size_t pos = startsWith(text, "\xEF\xBB\xBF") ? 3 : 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;

        if (line[0] == '[' && line.back() == ']') {
            std::string s = line.substr(1, line.size() - 2);
            bool numeric = !s.empty() && s.find_first_not_of("0123456789.") == std::string::npos;
            if (s == "project") { state = Head; sawProject = true; }
            else if (startsWith(s, "scene.")) { state = InScene; scene = toInt(s.substr(6)); p.scenes[scene]; }
            else if (numeric && s.find('.') == std::string::npos) {
                state = InObject;
                p.objects.emplace_back();
                p.objects.back().scene = scene;
            } else if (numeric && !p.objects.empty()) {
                state = InEffect;
                p.objects.back().effects.emplace_back();
            } else state = None;
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        switch (state) {
            case Head:
                if (key == "version") p.version = std::strtol(value.c_str(), nullptr, 10);
                if (key == "file") p.file = value;
                break;
            case InScene:
                if (key == "name") p.scenes[scene].name = value;
                if (key == "video.rate") p.scenes[scene].rate = std::strtod(value.c_str(), nullptr);
                if (key == "video.scale") p.scenes[scene].scale = std::strtod(value.c_str(), nullptr);
                break;
            case InObject: {
                auto& o = p.objects.back();
                if (key == "layer") o.layer = toInt(value);
                if (key == "frame") {
                    auto f = split(value, ',');
                    o.start = toInt(f.front());
                    o.end = toInt(f.back());
                }
                break;
            }
            case InEffect: {
                auto& e = p.objects.back().effects.back();
                if (key == "effect.name") e.name = value;
                else if (++items > MAX_ITEMS) {
                    error = "設定の数が多すぎるため、調べるのをやめました。";
                    return false;
                } else e.items.push_back({key, value});
                break;
            }
            default: break;
        }
    }
    if (!sawProject) {
        error = "AviUtl2 のプロジェクトファイル (.aup2) として読めませんでした。";
        return false;
    }
    // AviUtl2 は必ず改行で終える。オブジェクトに中身が無いまま終わることもない
    p.truncated = text.back() != '\n' || (!p.objects.empty() && (p.objects.back().effects.empty() || p.objects.back().effects.back().name.empty()));
    return true;
}

// 文字の途中で切り替えるフォント。"<@フォント名,B>" と "<s32,フォント名,B>"
inline std::vector<std::string> inlineFonts(const std::string& text) {
    std::vector<std::string> out;
    for (size_t at = 0; (at = text.find('<', at)) != std::string::npos; at++) {
        if (at + 1 >= text.size() || (text[at + 1] != 's' && text[at + 1] != '@')) continue;
        size_t end = text.find('>', at);
        if (end == std::string::npos) break;
        auto v = split(text.substr(at + 2, end - at - 2), ',');
        if (text[at + 1] == '@') {
            if (!v[0].empty() && v[0][0] != '+' && v[0][0] != '-') out.push_back(v[0]);  // <@+B> は太字などの指定
        } else if (v.size() > 1 && !v[1].empty() && v[0].find_first_not_of("0123456789.+-*") == std::string::npos) out.push_back(v[1]);
    }
    return out;
}

// 文字のプリセット "<$名前>"
inline std::vector<std::string> inlinePresets(const std::string& text) {
    std::vector<std::string> out;
    for (size_t at = 0; (at = text.find("<$", at)) != std::string::npos; at += 2) {
        size_t end = text.find('>', at);
        if (end == std::string::npos) break;
        if (end > at + 2) out.push_back(text.substr(at + 2, end - at - 2));
    }
    return out;
}

inline std::string place(const Project& p, const Object& o) {
    Scene s;
    auto it = p.scenes.find(o.scene);
    if (it != p.scenes.end()) s = it->second;
    double sec = s.rate > 0 ? o.start * s.scale / s.rate : 0;
    int whole = (int)sec;
    char buf[64];
    std::snprintf(buf, sizeof buf, " / レイヤー%d / %d:%02d.%02d", o.layer + 1, whole / 60, whole % 60,
                  (int)((sec - whole) * 100));
    return (s.name.empty() ? "シーン" + std::to_string(o.scene) : s.name) + buf;
}

// "始点,終点,移動方法,..." の形の値から移動方法の名前を取り出す。違う形なら空。
// 数値の並びの後ろに名前が来るもの（中間点あり）も同じ扱い。
inline std::string trackMode(const std::string& value) {
    auto v = split(value, ',');
    if (v.size() < 3 || !isNumber(v[0]) || !isNumber(v[1])) return "";
    for (size_t i = 2; i < v.size(); i++)
        if (!isNumber(v[i])) return v[i];
    return "";
}

inline bool isReverse(const std::string& speed) {
    for (auto& v : split(speed, ',')) {
        if (!isNumber(v)) break;
        if (std::strtod(v.c_str(), nullptr) < 0) return true;
    }
    return false;
}

inline std::string normalPath(std::string s) {
    for (char& c : s) c = c == '/' ? '\\' : (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
    return s;
}
inline std::string folderOf(const std::string& path) { return path.substr(0, path.find_last_of("\\/") + 1); }

// 元のパスと末尾のフォルダ名が最も長く一致する候補を選ぶ。決め手が無ければ空。
constexpr size_t SAME_PLACE = 1000;  // .aup2 から見た位置が、送り手のときと同じ
inline std::string chooseCandidate(const std::string& path, const std::vector<std::string>& candidates, const std::string& oldFolder = "",
                                   const std::string& newFolder = "", size_t* match = nullptr) {
    auto parts = [](const std::string& s) { return split(normalPath(s), '\\'); };
    auto want = parts(path);
    std::string from = normalPath(oldFolder), to = normalPath(newFolder), old = normalPath(path);
    size_t best = 0;
    std::string chosen;
    for (auto& c : candidates) {
        auto have = parts(c);
        size_t n = 0;
        while (n < want.size() && n < have.size() && want[want.size() - 1 - n] == have[have.size() - 1 - n]) n++;
        if (!from.empty() && !to.empty() && startsWith(old, from) && normalPath(c) == to + old.substr(from.size())) n = SAME_PLACE;
        if (n > best) { best = n; chosen = c; }
        else if (n == best) chosen.clear();
    }
    if (match) *match = best;
    return chosen;
}

// 素材のパスだけを差し替えた .aup2 の中身を返す。ほかの行は 1 バイトも変えない。
inline std::string repair(const std::string& text, const std::vector<Finding>& moved, const std::string& newProjectPath) {
    std::string out, section, effect;
    std::map<std::string, const Finding*> byName;
    for (auto& f : moved) byName.emplace(f.name, &f);
    for (size_t pos = 0; pos < text.size();) {
        size_t nl = text.find('\n', pos);
        size_t next = nl == std::string::npos ? text.size() : nl + 1;
        std::string line = text.substr(pos, next - pos);
        pos = next;
        size_t len = line.find_last_not_of("\r\n");
        std::string body = len == std::string::npos ? "" : line.substr(0, len + 1), eol = line.substr(body.size());
        size_t eq = body.find('=');
        size_t open = startsWith(body, "\xEF\xBB\xBF") ? 3 : 0;
        if (body.size() > open && body[open] == '[' && body.back() == ']') section = body.substr(open + 1, body.size() - open - 2);
        else if (eq != std::string::npos) {
            std::string value = body.substr(eq + 1);
            std::string key = body.substr(0, eq);
            if (section == "project" && key == "file") value = newProjectPath;
            else if (section.find('.') != std::string::npos && section.find_first_not_of("0123456789.") == std::string::npos) {
                if (key == "effect.name") effect = value;
                auto f = byName.find(value);
                if (f != byName.end() && f->second->at.count(effect + "\t" + key)) value = f->second->detail;
            }
            line = body.substr(0, eq + 1) + value + eol;
        }
        out += line;
    }
    return out;
}

// 調べ直しても同じものと分かる名前。"種類\t名前"。素材は場所が変わるのでファイル名で見る
inline std::string issueKey(const char* kind, const std::string& name) { return std::string(kind) + "\t" + name; }
inline std::string fileKey(const std::string& path) { return issueKey("素材", normalPath(path.substr(path.find_last_of("\\/") + 1))); }

inline Report diagnose(const Project& p, const Env& env) {
    Report r;
    r.projectVersion = p.version;
    r.hostVersion = env.version;
    r.objectCount = (int)p.objects.size();
    r.truncated = p.truncated;
    r.unreadable = p.objects.empty();
    r.inputPlugins = env.inputPlugins;
    std::map<std::pair<const void*, std::string>, size_t> index;
    auto add = [&index](std::vector<Finding>& list, const std::string& name, const std::string& where) -> Finding& {
        auto [slot, isNew] = index.try_emplace({&list, name}, list.size());
        if (isNew) list.emplace_back().name = name;
        auto* it = &list[slot->second];
        it->count++;
        if (it->places.size() < 5 && (it->places.empty() || it->places.back() != where)) it->places.push_back(where);
        return *it;
    };

    std::map<std::string, std::pair<std::string, size_t>> nearby;
    std::set<std::string> present;  // 今の場所にある素材
    std::string oldFolder = isDrivePath(p.file) ? folderOf(p.file) : "";
    for (auto& o : p.objects) {
        std::string where = place(p, o);
        for (auto& e : o.effects) {
            bool installed = env.effects.count(e.name) > 0;
            if (!e.name.empty() && !installed) add(r.effects, e.name, where);
            r.used[issueKey("エフェクト", e.name)]++;

            for (auto& i : e.items) {
                if (i.value.empty()) continue;
                std::string setting = e.name + " の「" + i.key + "」", mode = trackMode(i.value);
                if (installed && !env.hasItem(e.name, i.key)) add(r.versions, setting, where);
                r.used[issueKey("設定", setting)]++;
                if (i.key == "フォント") r.used[issueKey("フォント", i.value)]++;
                if (isDrivePath(i.value) || isNetworkPath(i.value)) {
                    r.used[fileKey(i.value)]++;
                    r.paths.insert(normalPath(i.value));
                }
                if (!mode.empty()) r.used[issueKey("動き", mode)]++;
                ItemType type = installed ? env.itemType(e.name, i.key) : ItemType::Unknown;

                if (type == ItemType::Font || (type == ItemType::Unknown && i.key == "フォント")) {
                    if (i.key != "フォント") r.used[issueKey("フォント", i.value)]++;
                    if (!env.fonts.count(i.value)) add(r.fonts, i.value, where);
                    continue;
                }
                if (i.key == "テキスト")
                    for (auto& x : inlinePresets(i.value)) add(r.presets, x, where);
                if (i.key == "テキスト")
                    for (auto& f : inlineFonts(i.value)) {
                        r.used[issueKey("フォント", f)]++;
                        if (!env.fonts.count(f)) add(r.fonts, f, where);
                    }
                bool path = isDrivePath(i.value) || isNetworkPath(i.value);
                if (type == ItemType::Shape && !path) {
                    r.used[issueKey("図形", i.value)]++;
                    if (!env.hasShape(i.value)) add(r.shapes, i.value, where);
                    continue;
                }
                if (path && type != ItemType::Other) {
                    // ネットワークパスには触らない。存在確認だけで相手のサーバーへ認証情報が送られうるため。
                    FileState st = isNetworkPath(i.value) ? FileState::NotChecked : env.fileState(i.value);
                    // 受け取ったフォルダ自体がネットワーク上なら、一覧を見るだけで有ると分かる
                    if (st == FileState::NotChecked && startsWith(normalPath(i.value), normalPath(env.folder)) && !env.folder.empty())
                        for (auto& c : env.findNearby(i.value))
                            if (normalPath(c) == normalPath(i.value)) st = FileState::Exists;
                    if (st == FileState::Exists) present.insert(normalPath(i.value));
                    if (st != FileState::Exists) {  // 届いたフォルダの中だけを探すので、ネットワークには触れない
                        auto known = nearby.find(i.value);
                        if (known == nearby.end()) {
                            size_t match = 0;
                            std::string to = chooseCandidate(i.value, env.findNearby(i.value), oldFolder, env.folder, &match);
                            known = nearby.emplace(i.value, std::make_pair(to, match)).first;
                        }
                        auto& f = add(!known->second.first.empty() ? r.movedFiles : st == FileState::NotChecked ? r.uncheckedFiles : r.files, i.value, where);
                        f.detail = known->second.first;
                        f.match = known->second.second;
                        f.at.insert(e.name + "\t" + i.key);
                    }
                    continue;
                }
                if (i.key == "再生速度" && isReverse(i.value)) {
                    std::string media;
                    for (auto& j : e.items)
                        if (j.key == "ファイル") media = j.value;
                    size_t cut = media.find_last_of("\\/");
                    if (cut != std::string::npos) media = media.substr(cut + 1);
                    add(r.reverse, e.name + (media.empty() ? "" : "「" + media + "」"), where);
                }
                // 再生位置や連番の表示番号に付く "開始,終了,再生範囲,0" は移動方法と形が同じだがスクリプトではない
                if (!mode.empty() && mode != "再生範囲" && !env.trackModes.count(mode) && type != ItemType::Other && !env.hostMode(mode)) add(r.trackModes, mode, where);
            }
        }
    }

    // 別々の素材が同じファイルにつながったら、確かなほうだけを残す
    std::map<std::string, std::map<std::string, size_t>> claims;
    for (auto& f : present) claims[f][f] = SAME_PLACE + 1;  // もう別の素材として使われている
    for (auto& f : r.movedFiles) claims[normalPath(f.detail)][normalPath(f.name)] = f.match;
    std::vector<Finding> kept;
    r.searchIncomplete = env.searchIncomplete();
    for (auto& f : r.movedFiles) {
        bool best = true;
        for (auto& [name, match] : claims[normalPath(f.detail)])
            if (name != normalPath(f.name) && match >= f.match) best = false;
        f.guess = f.match < 3 || (r.searchIncomplete && f.match < SAME_PLACE);
        if (best) kept.push_back(f);
        else {
            f.taken = f.detail;
            f.detail.clear();
            (isNetworkPath(f.name) ? r.uncheckedFiles : r.files).push_back(f);
        }
    }
    r.movedFiles = kept;
    return r;
}

inline std::string versionText(long v) {
    if (v <= 0) return "不明";
    char b[32];
    std::snprintf(b, sizeof b, "%ld.%ld.%ld", v / 1000000, v / 10000 % 100, v / 100 % 100);
    return b;
}

inline void section(std::string& s, const char* title, const std::vector<Finding>& list, const char* note,
                    const char* detailLabel = "") {
    if (list.empty()) return;
    s += "\n■ " + std::string(title) + "（" + std::to_string(list.size()) + " 件）\n";
    if (*note) s += "  " + std::string(note) + "\n";
    for (auto& f : list) {
        s += "  ・" + f.name + "  … " + std::to_string(f.count) + " か所\n";
        if (!f.detail.empty()) s += "      " + std::string(detailLabel) + f.detail + (f.guess ? "（フォルダの並びが違うので要確認）" : "") + "\n";
        if (!f.taken.empty()) s += "      同じ名前のファイルは、別の素材で使われています: " + f.taken + "\n      同じものなら、開いたあと AviUtl2 で指定し直してください。\n";
        for (auto& w : f.places) s += "      " + w + "\n";
        if (f.count > (int)f.places.size()) s += "      ほか\n";
    }
}

inline std::string versionLine(long host) {
    return std::string("受け取り診断 ") + PLUGIN_VERSION + " / AviUtl2 " + versionText(host) + "（動作確認済み: " + versionText(TESTED_HOST) + "）\n";
}

inline std::string reportText(const Report& r) {
    std::string s;
    if (r.truncated)
        return "■ ファイルが途中で切れている疑い\n  ダウンロードや転送が途中で終わったのかもしれません。もう一度送ってもらってください。\n  別のツールで編集したファイルや、AviUtl2 の更新で形式が変わったファイルなら、切れていなくてもこう出ることがあります。\n  送り直してもらっても同じなら、Issues に知らせてください。\n  残りの部分に何が使われているか分からないので、足りないものの一覧は出しません。\n\n" + versionLine(r.hostVersion);
    if (r.unreadable)
        return "■ オブジェクトを 1 つも読み取れませんでした\n  空の作品なら問題ありません。\n  そうでなければ、AviUtl2 の更新でファイルの形式が変わり、このプラグインが読めなくなった可能性があります。\n  足りないものがあっても分からないので、控えを残してから開いてください。\n\n" + versionLine(r.hostVersion);
    size_t broken = r.missing(), check = r.look();
    s += "足りないもの " + std::to_string(broken) + " 件 / 見た目を確認したいもの " + std::to_string(check) + " 件（オブジェクト " +
         std::to_string(r.objectCount) + " 個）\n";
    if (!r.movedFiles.empty())
        s += "場所が変わった素材 " + std::to_string(r.movedFiles.size()) + " 件は「素材の場所を直す」で直せます。\n";
    if (broken) s += "揃うまでは上書き保存せず、届いた .aup2 の控えを残してください。\n";
    if (r.projectVersion > r.hostVersion)
        s += "\n■ 本体のバージョンが古い\n  作成: " + versionText(r.projectVersion) + " / この環境: " + versionText(r.hostVersion) + "\n";
    section(s, "入っていないエフェクト（スクリプト・プラグイン）", r.effects,
            "この状態で開いて保存すると、使っているオブジェクトごと消えます。後から入れても戻りません。");
    section(s, "見つからない素材", r.files, "受け取ったフォルダの中に、これと決められるファイルがありません。");
    if (r.searchIncomplete) s += "  受け取ったフォルダに、パスが長すぎるなどで探せなかった場所があります。中にファイルがないか確かめてください。\n";
    section(s, "場所が変わった素材", r.movedFiles, "", "今の場所: ");
    section(s, "入っていないフォント", r.fonts, "別のフォントで表示されます。この状態で保存すると元のフォント名が消え、後から入れても戻りません。");
    section(s, "入っていない図形・ワイプ", r.shapes, "円などの別の形に替わります。この状態で保存すると元の名前が消え、後から入れても戻りません。");
    section(s, "入っていない移動方法（スクリプト）", r.trackModes, "この状態で開いて保存すると、動きの設定が消えて固定値になります。");
    section(s, "エフェクトのバージョン違いの疑い", r.versions, "この環境のエフェクトに無い設定が使われています。");
    section(s, "名前を手がかりにつないだ素材", r.guessed, "同じ名前の別のファイルかもしれません。開いたあと、絵や音が合っているか確かめてください。");
    section(s, "文字のプリセット", r.presets, "この環境にあるかは調べられません。文字の見た目を確かめてください。");
    section(s, "逆再生", r.reverse, "動画を読む入力プラグインが相手と違うと、コマがずれることがあります。");
    if (!r.reverse.empty()) {
        s += "  この環境の入力プラグイン: ";
        for (size_t i = 0; i < r.inputPlugins.size(); i++) s += (i ? "、" : "") + r.inputPlugins[i];
        s += r.inputPlugins.empty() ? "なし\n" : "\n";
    }
    section(s, "ネットワーク上の素材", r.uncheckedFiles, "受け取ったフォルダの中に、これと決められるファイルがありません。安全のため、元の場所には接続していません。");
    s += "\n調べていないもの: スクリプトのコード内で読むファイル、名前が同じで中身だけ違うもの\n";
    s += versionLine(r.hostVersion);
    return s;
}

enum class Verdict { Ok, Note, Caution, Stop };
struct Banner { Verdict verdict; std::string text; };
inline Banner banner(const Report& r) {
    auto n = [](size_t v) { return std::to_string(v); };
    if (r.truncated) return {Verdict::Stop, "ファイルが途中で切れている可能性があります\nもう一度送ってもらうことをおすすめします"};
    if (r.unreadable) return {Verdict::Caution, "中身を読み取れませんでした\n問題がないという意味ではありません（下の説明）"};
    if (r.lossy()) return {Verdict::Stop, "開くとデータが欠ける可能性があります\n足りないものは「相手に聞く文をコピー」で聞けます"};
    if (!r.movedFiles.empty()) return {Verdict::Caution, "素材 " + n(r.movedFiles.size()) + " 件の場所が変わっています\n「素材の場所を直す」を押してから開くことをおすすめします"};
    if (!r.fonts.empty()) return {Verdict::Caution, "フォントが " + n(r.fonts.size()) + " 件足りません\n開いて保存すると、別のフォントに置き換わったままになります"};
    if (!r.shapes.empty()) return {Verdict::Caution, "図形やワイプが " + n(r.shapes.size()) + " 件足りません\n開いて保存すると、別の形に替わったままになります"};
    if (r.missing()) return {Verdict::Caution, "素材が " + n(r.missing()) + " 件足りません\n警告が出ないまま、見た目が変わる可能性があります"};
    if (!r.versions.empty() || r.projectVersion > r.hostVersion) return {Verdict::Caution, "本体かエフェクトのバージョンが違う可能性があります\n開いたあと、見た目を確認することをおすすめします"};
    if (!r.uncheckedFiles.empty()) return {Verdict::Caution, "ネットワーク上の素材 " + n(r.uncheckedFiles.size()) + " 件は、確認していません\n開けないときは、ファイルを送ってもらってください"};
    if (r.look()) return {Verdict::Caution, "足りないものは、ありません\n見た目を確かめたいものが " + n(r.look()) + " 件あります（下の一覧）"};
    return {Verdict::Ok, "チェックでは、この共有プロジェクトに\n問題は見つかりませんでした"};
}

// ---- 直しては調べ直す、の記録 ----
struct Seen { bool open = true; int count = 0; bool left = false; };  // open: 前回のチェックで足りなかった。left: 作品から減ったと知らせた
struct History { std::string project, last; int checks = 0; std::map<std::string, Seen> items; std::set<std::string> guesses; };
struct Progress { int checks = 0; size_t remain = 0; std::vector<std::string> fixedNow, fixedBefore, added, gone, left; };

inline Progress update(History& h, Report& r) {  // r.guessed も埋める
    for (auto& g : h.guesses)
        if (r.paths.count(normalPath(g))) r.guessed.emplace_back().name = g, r.guessed.back().count = 1;
    std::set<std::string> now;
    for (auto& f : r.effects) now.insert(issueKey("エフェクト", f.name));
    for (auto& f : r.fonts) now.insert(issueKey("フォント", f.name));
    for (auto& f : r.shapes) now.insert(issueKey("図形", f.name));
    for (auto& f : r.trackModes) now.insert(issueKey("動き", f.name));
    for (auto& f : r.versions) now.insert(issueKey("設定", f.name));
    for (auto* list : {&r.files, &r.movedFiles, &r.uncheckedFiles})
        for (auto& f : *list) now.insert(fileKey(f.name));
    auto used = [&](const std::string& k) { auto it = r.used.find(k); return it == r.used.end() ? 0 : it->second; };

    Progress p;
    p.checks = ++h.checks;
    p.remain = r.missing() + r.movedFiles.size() + r.versions.size();  // ネットワーク上の素材は、減らせないことがあるので数えない
    // 入っていないエフェクトの設定は調べられないので、直ったとは言わない
    auto unknown = [&](const std::string& k) {
        return std::any_of(r.effects.begin(), r.effects.end(), [&](const Finding& f) { return startsWith(k, issueKey("設定", f.name + " の「")); });
    };
    for (auto& [k, s] : h.items) {
        if (now.count(k)) {
            if (!s.open && !s.left) p.added.push_back(k);
            if (s.open && used(k) < s.count) p.gone.push_back(k);  // 足りないまま、一部が減った
            s = {true, used(k), false};
        } else if (s.left && used(k) < s.count) p.left.push_back(k);  // 知らせるのは一度だけ。自分で変えたのなら、もう問題ではない
        else if (s.open && unknown(k)) continue;
        else if (s.open && used(k) < s.count) {  // 足りないまま作品から減った。直ったとは言わない
            p.gone.push_back(k);
            s.open = false, s.left = true;
        } else {
            (s.open || s.left ? p.fixedNow : p.fixedBefore).push_back(k);
            s.open = s.left = false;
        }
    }
    for (auto& k : now)
        if (h.items.emplace(k, Seen{true, used(k)}).second && p.checks > 1) p.added.push_back(k);
    return p;
}

inline std::string progressText(const Progress& p) {
    if (p.checks < 2 && p.gone.empty() && p.left.empty()) return "";
    auto n = [](size_t v) { return std::to_string(v); };
    std::string s = "■ 直り具合（" + std::to_string(p.checks) + " 回目のチェック）\n  直った " + n(p.fixedNow.size() + p.fixedBefore.size()) +
                    " 件 / 残り " + n(p.remain) + " 件" + (p.added.empty() ? "" : " / 新しく見つかった " + n(p.added.size()) + " 件") + "\n";
    auto list = [&](const char* mark, const std::vector<std::string>& v) {
        for (auto& k : v) {
            size_t tab = k.find('\t');
            s += std::string("  ") + mark + k.substr(tab + 1) + "（" + k.substr(0, tab) + "）\n";
        }
    };
    list("✓ 今回直った: ", p.fixedNow);
    list("✓ ", p.fixedBefore);
    list("＋ 新しく: ", p.added);
    if (!p.gone.empty()) {
        s += "\n■ 作品から減ったもの（" + n(p.gone.size()) + " 件）\n  自分や送り手が、消したり置き換えたりしたのなら問題ありません。\n  覚えがなければ、足りないまま保存して欠けた可能性があります。届いたファイルからやり直してください。\n";
        list("・", p.gone);
    }
    if (!p.left.empty()) {
        s += "\n■ 前のチェックのあと、作品から減ったもの（" + n(p.left.size()) + " 件）\n  自分や送り手が変えたのなら、そのままで構いません。\n";
        list("・", p.left);
    }
    if (!p.remain && p.gone.empty())
        s += "\nそれでも違って見えるときは、逆再生のコマずれか、エフェクトのバージョン違いかもしれません。\n送り手に、書き出した動画を見本としてもらうと比べられます。\n";
    return s + "\n";
}

inline Banner banner(const Report& r, const Progress& p) {
    Banner b = banner(r);
    size_t fixed = p.fixedNow.size() + p.fixedBefore.size();
    if (!p.gone.empty() && b.verdict != Verdict::Stop)
        return {Verdict::Caution, "足りなかったものが、作品から減っています\n替えた覚えがなければ、欠けた可能性があります"};
    if (!p.left.empty() && b.verdict == Verdict::Ok)
        return {Verdict::Note, "チェックで見つかる問題は、ありません\n前に作品から減ったものが " + std::to_string(p.left.size()) + " 件あります（下の一覧）"};
    if (!fixed) return b;
    if (b.verdict == Verdict::Ok) return {Verdict::Ok, "見つかっていた " + std::to_string(fixed) + " 件は、すべて直りました\nチェックで見つかる問題は、もうありません"};
    b.text.insert(b.text.find('\n'), "（" + std::to_string(fixed) + " 件は直りました）");
    return b;
}

// 同じ作品とみなす名前。「○○_修復2.aup2」は「○○.aup2」の続き
inline std::string projectKey(std::string path) {
    size_t dot = path.rfind(".aup2"), at = path.rfind("_修復");
    if (dot == std::string::npos || at == std::string::npos || at > dot) return path;
    size_t digits = at + std::string("_修復").size();
    if (path.substr(digits, dot - digits).find_first_not_of("0123456789") != std::string::npos) return path;
    return projectKey(path.substr(0, at) + path.substr(dot));
}

// 記録の読み書き。1 行 1 件のタブ区切り。壊れた行は捨てる
inline std::string saveHistory(const std::vector<History>& all) {
    std::string s;
    for (auto& h : all) {
        s += "P\t" + std::to_string(h.checks) + "\t" + h.project + "\t" + h.last + "\n";
        for (auto& [k, v] : h.items) s += std::string("I\t") + (v.open ? "1" : v.left ? "2" : "0") + "\t" + std::to_string(v.count) + "\t" + k + "\n";
        for (auto& g : h.guesses) s += "G\t" + g + "\n";
    }
    return s;
}
inline std::vector<History> loadHistory(const std::string& text) {
    std::vector<History> all;
    for (auto& line : split(text, '\n')) {
        auto v = split(line, '\t');
        if (v.size() == 4 && v[0] == "P") all.push_back({v[2], v[3], toInt(v[1]), {}, {}});
        if (v.size() == 2 && v[0] == "G" && !all.empty()) all.back().guesses.insert(v[1]);
        if (v.size() == 5 && v[0] == "I" && !all.empty()) all.back().items[v[3] + "\t" + v[4]] = {v[1] == "1", toInt(v[2]), v[1] == "2"};
    }
    return all;
}

// 開いた後の中身を、開く前のファイルと突き合わせて、失われたものを返す。
struct Loss { size_t objects = 0, kept = 0; std::vector<Finding> lost; };
inline Loss compareOpened(const Project& before, const Project& after) {
    Loss r;
    r.objects = before.objects.size();
    auto spot = [](const Object& o) { return std::make_tuple(o.scene, o.layer, o.start, o.end); };
    std::map<std::tuple<int, int, int, int>, std::vector<const Object*>> rest;  // 同じ場所のものは後ろから取り出す
    for (size_t i = after.objects.size(); i--;) rest[spot(after.objects[i])].push_back(&after.objects[i]);
    auto lose = [&](const std::string& name, const Object& o) { auto& f = r.lost.emplace_back(); f.name = name; f.count = 1; f.places = {place(before, o)}; };
    for (auto& o : before.objects) {
        const Object* match = nullptr;
        auto found = rest.find(spot(o));
        if (found != rest.end() && !found->second.empty()) {
            match = found->second.back();
            found->second.pop_back();
        }
        if (!match) {
            lose("オブジェクト" + (o.effects.empty() ? "" : "「" + o.effects[0].name + "」"), o);
            continue;
        }
        r.kept++;
        size_t from = 0;
        for (auto& e : o.effects) {
            size_t at = from;
            while (at < match->effects.size() && match->effects[at].name != e.name) at++;
            if (at == match->effects.size()) {
                lose("エフェクト「" + e.name + "」", o);
                continue;
            }
            from = at + 1;
            std::set<size_t> seen;
            for (auto& i : e.items) {
                auto& now = match->effects[at].items;
                size_t k = 0;
                while (k < now.size() && (now[k].key != i.key || seen.count(k))) k++;
                if (k == now.size()) lose(e.name + " の設定「" + i.key + "」", o);
                else {
                    seen.insert(k);
                    // 入っていないフォントは、読み込んだ時点で別のフォント名に置き換わる
                    static const std::set<std::string> shapeKeys = {"図形の種類", "ワイプの種類", "形状", "先端図形", "図形名"};
                    if (shapeKeys.count(i.key) && i.value != now[k].value) lose("図形「" + i.value + "」→「" + now[k].value + "」", o);
                    if (i.key == "フォント" && i.value != now[k].value) lose("フォント「" + i.value + "」→「" + now[k].value + "」", o);
                    std::string was = trackMode(i.value), is = trackMode(now[k].value);
                    if (was != is && !was.empty()) lose(e.name + "「" + i.key + "」の動き「" + was + "」" + (is.empty() ? "" : "→「" + is + "」"), o);
                    if (isDrivePath(i.value) && now[k].value.empty()) lose("素材「" + i.value + "」の指定", o);
                }
            }
        }
    }
    return r;
}

// 送り手にそのまま送れる文面
inline std::string requestText(const Report& r) {
    std::string s = "プロジェクト、ありがとうございます。\nこちらの AviUtl2 でも同じように表示できるように、分かる範囲で教えてください。\n";
    auto list = [&](const char* title, const std::vector<Finding>& v) {
        if (v.empty()) return;
        s += "\n" + std::string(title) + "\n";
        for (auto& f : v) s += "・" + f.name + (f.places.empty() ? "" : "（" + f.places[0] + (f.count > 1 ? " ほか" : "") + "）") + "\n";
    };
    list("【エフェクト】入手先とバージョンを教えてください", r.effects);
    list("【移動方法のスクリプト】入手先とバージョンを教えてください（AviUtl2 に最初からあるものなら、そう書いてください）", r.trackModes);
    list("【エフェクトの版】こちらの版に無い設定があります。お使いのバージョンを教えてください", r.versions);
    std::vector<Finding> files;  // 手元にありそうなものは聞かない
    for (auto* v : {&r.files, &r.uncheckedFiles})
        for (auto& f : *v)
            if (f.taken.empty()) files.push_back(f);
    list("【素材】ファイルを送ってください", files);
    list("【フォント】入手先を教えてください", r.fonts);
    list("【図形・ワイプ】ファイルを送ってください", r.shapes);
    list("【文字のプリセット】設定を教えてください", r.presets);
    if (!r.reverse.empty())
        s += "\n【入力プラグイン】逆再生のコマを合わせたいので、動画の読み込みに使っているプラグイン（L-SMASH Works など）とバージョンを教えてください\n";
    // 「前から入っていた」としか言えない人もいる。分からなくても返事ができるように
    if (r.lossy() || !r.fonts.empty()) s += "\n入手先が分からないものは、そのままで大丈夫です。\n";
    s += "\n見比べたいので、書き出した動画ももらえると助かります（画質は低くて大丈夫です）。\n";
    return s;
}

}  // namespace v2ad
