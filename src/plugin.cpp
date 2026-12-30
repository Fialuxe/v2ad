// 受け取り診断: 届いた .aup2 に対して、この環境に足りないものを調べる汎用プラグイン。
#define NOMINMAX
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdint.h>

#include <filesystem>

#include "../sdk/plugin2.h"
#include "core.h"

#define V2AD_WIDE2(s) L##s
#define V2AD_WIDE(s) V2AD_WIDE2(s)
#define PLUGIN_NAME L"受け取り診断"

namespace {

enum { ID_PICK = 1001, ID_CURRENT, ID_COPY, ID_TEXT, ID_REPAIR, ID_OPEN, ID_BANNER, ID_AGAIN };
constexpr size_t MAX_FILE_BYTES = 64u << 20;
constexpr int MAX_NEARBY_ENTRIES = 20000;
constexpr size_t MAX_HISTORY = 50;
constexpr LPCWSTR COPY_LABEL = L"相手に聞く文をコピー";

EDIT_HANDLE* editHandle;
DWORD hostVersion;
std::wstring currentProject;
std::string request;
std::wstring diagnosedPath;
std::string diagnosedText, shown;
size_t stillMissing;  // 足りないもの、確かめたいもの。開いた中身に欠けが無くても残る
std::vector<v2ad::Finding> moved;
std::set<std::string> newGuesses;  // 今つないだうち、別物かもしれないもの。次の記録に入れる
HWND buttons[6], textBox, bannerBox;
HFONT font, boldFont;
HBRUSH bannerBrush;

COMMON_PLUGIN_TABLE pluginTable = {PLUGIN_NAME, L"受け取り診断 version " V2AD_WIDE(V2AD_VERSION) L" by Fialuxe"};

// 例外を AviUtl2 に渡すと、編集中の作品ごと落ちる。必ずここで止める
template <class F> bool safely(F f) noexcept {
    try {
        f();
        return true;
    } catch (...) {
        return false;
    }
}

std::string narrow(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
std::wstring crlf(const std::string& s) {
    std::wstring out;
    for (wchar_t c : widen(s)) {
        if (c == L'\n') out += L'\r';
        out += c;
    }
    return out;
}
std::wstring lower(std::wstring s) {
    CharLowerBuffW(s.data(), (DWORD)s.size());
    return s;
}

bool readFile(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;
    bool ok = GetFileSizeEx(h, &size) && (uint64_t)size.QuadPart <= MAX_FILE_BYTES;
    if (ok) {
        out.resize((size_t)size.QuadPart);
        DWORD got = 0;
        ok = out.empty() || (ReadFile(h, out.data(), (DWORD)out.size(), &got, nullptr) && got == out.size());
    }
    CloseHandle(h);
    return ok;
}

// AviUtl2 本体に最初からある名前か。更新で増えたものを「足りない」と見誤らないように、本体の中の文字列を見る。
// 「加速」などは別の用途でも本体に入っているので、同じ仲間（near）のすぐそばにあるものだけを認める
bool hostKnows(const std::wstring& name, const std::wstring& near) {
    static const std::wstring exe = [] {
        wchar_t path[MAX_PATH] = L"";
        std::string raw;
        if (GetModuleFileNameW(nullptr, path, MAX_PATH)) readFile(path, raw);
        std::wstring w(raw.size() / 2, 0);
        memcpy(w.data(), raw.data(), w.size() * 2);
        return w;
    }();
    size_t at = exe.find(L'\0' + near + L'\0');
    if (name.empty() || at == std::wstring::npos) return false;
    size_t from = at > 256 ? at - 256 : 0;
    return exe.substr(from, 512).find(L'\0' + name + L'\0') != std::wstring::npos;
}
// 本体に付属する .tra2 の中の "@名前"。スクリプトの一覧 API には出てこない
std::set<std::string> bundledTrackModes() {
    wchar_t path[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::string text;
    std::set<std::string> out;
    if (readFile(std::wstring(path).substr(0, std::wstring(path).find_last_of(L'\\') + 1) + L"script.tra2", text))
        for (auto& line : v2ad::split(text, '\n'))
            if (!line.empty() && line[0] == '@') out.insert(line.substr(1, line.find_last_not_of('\r')));
    return out;
}

v2ad::Env makeEnv(const std::wstring& projectPath) {
    using namespace v2ad;
    Env env;
    env.version = (long)hostVersion;
    editHandle->enum_effect_name(&env, [](void* p, LPCWSTR name, int, int) { safely([&] { ((Env*)p)->effects.insert(narrow(name)); }); });
    editHandle->enum_font_name(&env, [](void* p, LPCWSTR name) { safely([&] { ((Env*)p)->fonts.insert(narrow(name)); }); });
    // 本体の標準エフェクトは、一覧に出ない設定をファイルに書くことがあるので、後から入れたものだけを比べる
    auto added = std::make_shared<std::set<std::string>>();
    editHandle->enum_module_info(added.get(), [](void* p, MODULE_INFO* m) {
        if (m->type == MODULE_INFO::TYPE_SCRIPT_FILTER || m->type == MODULE_INFO::TYPE_SCRIPT_OBJECT ||
            m->type == MODULE_INFO::TYPE_SCRIPT_CAMERA || m->type == MODULE_INFO::TYPE_PLUGIN_FILTER)
            safely([&] { ((std::set<std::string>*)p)->insert(narrow(m->name)); });
    });
    env.trackModes = bundledTrackModes();
    env.trackModes.insert({"直線移動", "直線移動(時間制御)", "直線移動(回転)", "補間移動", "補間移動(時間制御)", "補間移動(回転)", "瞬間移動", "ランダム移動", "移動量指定"});
    env.hostMode = [](const std::string& name) { return hostKnows(widen(name), L"直線移動"); };
    auto shapes = std::make_shared<std::set<std::string>>();
    if (hostVersion >= 2012000) {  // この 2 つは 2.1.20 から。古い版で呼ぶと落ちる
        editHandle->enum_figure_name(shapes.get(), [](void* p, LPCWSTR name) { safely([&] { ((std::set<std::string>*)p)->insert(narrow(name)); }); });
        editHandle->enum_transition_name(shapes.get(), [](void* p, LPCWSTR name) { safely([&] { ((std::set<std::string>*)p)->insert(narrow(name)); }); });
    }
    auto effects = env.effects;
    env.hasShape = [shapes, effects](const std::string& name) {
        return hostVersion < 2012000 || shapes->count(name) || effects.count(name + "(シーンチェンジ)") || name == "クロスフェード" || hostKnows(widen(name), L"クロスフェード");
    };
    editHandle->enum_module_info(&env, [](void* p, MODULE_INFO* m) {
        auto& e = *(Env*)p;
        safely([&] {
            if (m->type == MODULE_INFO::TYPE_SCRIPT_TRACK) e.trackModes.insert(narrow(m->name));
            if (m->type == MODULE_INFO::TYPE_PLUGIN_INPUT) e.inputPlugins.push_back(narrow(m->information ? m->information : m->name));
        });
    });

    auto cache = std::make_shared<std::map<std::string, std::map<std::string, int>>>();
    env.itemType = [cache](const std::string& effect, const std::string& key) {
        auto found = cache->find(effect);
        if (found == cache->end()) {
            found = cache->emplace(effect, std::map<std::string, int>{}).first;
            editHandle->enum_effect_item(widen(effect).c_str(), &found->second, [](void* p, LPCWSTR name, int type) {
                safely([&] { (*(std::map<std::string, int>*)p)[narrow(name)] = type; });
            });
        }
        auto it = found->second.find(key);
        if (it == found->second.end()) return ItemType::Unknown;
        if (key == "ワイプの種類" || (effect == "シーンチェンジ" && key == "種類") || key == "図形の種類") return ItemType::Shape;
        switch (it->second) {
            case EDIT_HANDLE::EFFECT_ITEM_TYPE_FILE:
            case EDIT_HANDLE::EFFECT_ITEM_TYPE_COMBO:  // 縁取りのパターン画像、画像合成など
            case EDIT_HANDLE::EFFECT_ITEM_TYPE_MASK:
            case EDIT_HANDLE::EFFECT_ITEM_TYPE_FOLDER: return ItemType::File;
            case EDIT_HANDLE::EFFECT_ITEM_TYPE_FIGURE: return ItemType::Shape;
            case EDIT_HANDLE::EFFECT_ITEM_TYPE_FONT: return ItemType::Font;
            case EDIT_HANDLE::EFFECT_ITEM_TYPE_NUMBER: return ItemType::Unknown;
            default: return ItemType::Other;
        }
    };
    env.hasItem = [cache, added, itemType = env.itemType](const std::string& effect, const std::string& key) {
        if (!added->count(effect)) return true;
        itemType(effect, key);  // 一覧を用意させる
        auto& items = (*cache)[effect];
        return items.empty() || items.count(key) > 0;
    };
    auto deadDrives = std::make_shared<std::map<wchar_t, bool>>();
    env.fileState = [deadDrives](const std::string& path) {
        // 切れたネットワークドライブを、素材の数だけ待たない
        wchar_t drive[] = {widen(path)[0], L':', L'\\', 0};
        auto [dead, isNew] = deadDrives->try_emplace(drive[0], false);
        if (isNew) dead->second = GetDriveTypeW(drive) == DRIVE_REMOTE && GetFileAttributesW(drive) == INVALID_FILE_ATTRIBUTES;
        if (dead->second) return FileState::Missing;
        return GetFileAttributesW(widen(path).c_str()) == INVALID_FILE_ATTRIBUTES ? FileState::Missing : FileState::Exists;
    };

    // .aup2 のあるフォルダの下を最初に必要になったとき 1 回だけ調べる
    auto index = std::make_shared<std::map<std::wstring, std::vector<std::string>>>();
    auto built = std::make_shared<bool>(false), incomplete = std::make_shared<bool>(false);
    std::wstring root = projectPath.substr(0, projectPath.find_last_of(L"\\/") + 1);
    env.folder = narrow(root);
    env.searchIncomplete = [incomplete] { return *incomplete; };
    env.findNearby = [index, built, incomplete, root](const std::string& path) -> std::vector<std::string> {
        if (!*built) {
            *built = true;
            // 近い階層から順に。読めないフォルダは飛ばして、探しきれなかったと伝える
            std::vector<std::wstring> folders = {root};
            int n = 0;
            for (size_t i = 0; i < folders.size(); i++) {
                WIN32_FIND_DATAW d;
                HANDLE h = FindFirstFileW((folders[i] + L"*").c_str(), &d);
                if (h == INVALID_HANDLE_VALUE) {
                    *incomplete = true;
                    continue;
                }
                do {
                    std::wstring name = d.cFileName;
                    if (name == L"." || name == L"..") continue;
                    if (++n > MAX_NEARBY_ENTRIES) break;
                    bool link = (d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
                                (d.dwReserved0 == IO_REPARSE_TAG_SYMLINK || d.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT);
                    if (folders[i].size() + name.size() >= MAX_PATH) *incomplete = true;  // 見つけても AviUtl2 が開けない長さ
                    else if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) (*index)[lower(name)].push_back(narrow(folders[i] + name));
                    else if (!link) folders.push_back(folders[i] + name + L"\\");  // リンクをたどると、外に出たり終わらなかったりする
                } while (FindNextFileW(h, &d));
                FindClose(h);
                if (n > MAX_NEARBY_ENTRIES) {
                    *incomplete = true;
                    break;
                }
            }
        }
        std::wstring w = widen(path);
        auto found = index->find(lower(w.substr(w.find_last_of(L"\\/") + 1)));
        return found == index->end() ? std::vector<std::string>{} : found->second;
    };
    return env;
}

// 今開いている作品の中身。保存していない編集も含む。一時ファイルに書き出させて読み、すぐ消す
bool readLive(std::string& out) {
    wchar_t dir[MAX_PATH + 1], temp[MAX_PATH + 1];
    if (!GetTempPathW(MAX_PATH, dir) || !GetTempFileNameW(dir, L"v2a", 0, temp)) return false;
    std::wstring keep = currentProject;  // 保存の通知で一時ファイルの場所に変わるのを防ぐ
    bool ok = editHandle->save_project_file(temp) && readFile(temp, out);
    currentProject = keep;
    DeleteFileW(temp);
    return ok;
}

// チェックの記録。エフェクトを入れると再起動が要るので、ファイルに残す。先頭が最後に調べた作品
std::filesystem::path historyFile() {
    wchar_t dir[MAX_PATH + 1];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH);
    return n && n < MAX_PATH ? std::filesystem::path(dir) / L"ReceiveCheck" / L"history.txt" : std::filesystem::path();
}
std::vector<v2ad::History> readHistory() {
    std::string text;
    auto file = historyFile();
    return !file.empty() && readFile(file.wstring(), text) ? v2ad::loadHistory(text) : std::vector<v2ad::History>{};
}
v2ad::Progress remember(const std::wstring& path, v2ad::Report& report, bool onlyIfNew = false) {
    auto all = readHistory();
    std::string key = v2ad::projectKey(narrow(path));
    v2ad::History h{key, "", 0, {}, {}};
    for (size_t i = 0; i < all.size(); i++)
        if (lower(widen(all[i].project)) == lower(widen(key))) {
            if (onlyIfNew) return {};
            h = all[i];
            all.erase(all.begin() + i);
            break;
        }
    h.last = narrow(path);
    if (!onlyIfNew) h.guesses.merge(newGuesses), newGuesses.clear();
    auto progress = v2ad::update(h, report);
    if (onlyIfNew) h.checks = 0;
    all.insert(all.begin(), h);
    if (all.size() > MAX_HISTORY) all.resize(MAX_HISTORY);
    // 書けなくてもチェックは続ける。次回に前回との差が出ないだけ
    std::string data = v2ad::saveHistory(all);
    auto file = historyFile(), temp = file;
    if (file.empty()) return progress;
    temp += L".new";
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return progress;
    DWORD wrote = 0;
    bool ok = WriteFile(f, data.data(), (DWORD)data.size(), &wrote, nullptr) && wrote == data.size();
    CloseHandle(f);
    if (!ok || !MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileW(temp.c_str());
    return progress;
}

void show(const std::string& s) {
    shown = s;
    SetWindowTextW(textBox, crlf(s).c_str());
}

void setBanner(const std::string& s, COLORREF color) {
    if (bannerBrush) DeleteObject(bannerBrush);
    bannerBrush = CreateSolidBrush(color);
    SetWindowTextW(bannerBox, widen(s).c_str());
    InvalidateRect(bannerBox, nullptr, TRUE);
}
constexpr COLORREF GRAY = RGB(90, 96, 108), GREEN = RGB(19, 122, 82), AMBER = RGB(166, 92, 0), RED = RGB(190, 38, 30);

void run(const std::wstring path, const std::string& note = "", bool wantLive = false) {
    request.clear();
    moved.clear();
    EnableWindow(buttons[2], FALSE);
    EnableWindow(buttons[3], FALSE);
    EnableWindow(buttons[4], FALSE);
    setBanner("チェックできませんでした", GRAY);
    SetWindowTextW(buttons[3], COPY_LABEL);
    std::string text, error;
    v2ad::Project project;
    // 開いている作品なら、保存していない編集も含めて今の中身を見る
    bool live = wantLive && !currentProject.empty() && lower(currentProject) == lower(path) && readLive(text);
    if (!live && !readFile(path, text)) return show("ファイルを読めませんでした（64 MB を超えるものは調べられません）。\n" + narrow(path));
    if (!v2ad::parse(text, project, error)) return show(error + "\n" + narrow(path) + "\n\n" + v2ad::versionLine((long)hostVersion));
    HCURSOR old = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    auto env = makeEnv(path);
    std::string saved;
    v2ad::Project disk;
    if (live && readFile(path, saved) && v2ad::parse(saved, disk, error)) {
        auto first = v2ad::diagnose(disk, env);
        remember(path, first, true);
    }
    auto report = v2ad::diagnose(project, env);
    SetCursor(old);
    request = v2ad::requestText(report);
    bool ask = !report.effects.empty() || !report.files.empty() || !report.uncheckedFiles.empty() || !report.fonts.empty() || !report.trackModes.empty() ||
               !report.reverse.empty() || !report.versions.empty();
    diagnosedPath = path;
    diagnosedText = text;
    moved = report.movedFiles;
    if (report.truncated || report.unreadable) {  // 全体が分からないので、記録にも残さない
        auto b = v2ad::banner(report);
        setBanner(b.text, report.truncated ? RED : AMBER);
        EnableWindow(buttons[5], TRUE);
        return show(narrow(path) + "\n\n" + v2ad::reportText(report));
    }
    EnableWindow(buttons[2], !moved.empty());
    EnableWindow(buttons[3], ask);
    auto progress = remember(path, report);
    stillMissing = report.missing() + report.look();
    EnableWindow(buttons[5], TRUE);
    auto b = v2ad::banner(report, progress);
    setBanner(b.text, b.verdict == v2ad::Verdict::Ok ? GREEN : b.verdict == v2ad::Verdict::Note ? GRAY : b.verdict == v2ad::Verdict::Caution ? AMBER : RED);
    // 開くと失われるもの、直せるものが残っている間は開かせない
    bool ready = report.lossy() == 0 && moved.empty();
    EnableWindow(buttons[4], !live && ready);
    std::string why = live || ready ? "" : "足りないエフェクトと動きが揃い、素材の場所を直し終わると、「共有プロジェクトが開いて大丈夫か確かめる」を押せます。\n\n";
    show(note + narrow(path) + (live ? "（開いている今の中身）" : "") + "\n\n" + why + v2ad::progressText(progress) + v2ad::reportText(report));
}

void pick(HWND hwnd) {
    wchar_t file[32768] = L"";
    OPENFILENAMEW o = {};
    o.lStructSize = sizeof o;
    o.hwndOwner = GetAncestor(hwnd, GA_ROOT);
    o.lpstrFilter = L"AviUtl2 プロジェクト (*.aup2)\0*.aup2\0";
    o.lpstrFile = file;
    o.nMaxFile = 32768;
    o.lpstrTitle = L"診断する .aup2 を選ぶ（開かずに調べます）";
    o.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&o)) run(file);
}

// 届いたファイルには触れず、隣に新しいファイルを作る。既にある名前は使わない。
void writeRepaired() {
    std::filesystem::path src(diagnosedPath);
    for (int n = 1; n < 100; n++) {
        std::wstring name = src.stem().wstring() + L"_修復" + (n > 1 ? std::to_wstring(n) : L"") + L".aup2";
        std::wstring dst = (src.parent_path() / name).wstring();
        HANDLE h = CreateFileW(dst.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_EXISTS) continue;
            break;
        }
        std::string data = v2ad::repair(diagnosedText, moved, narrow(dst));
        DWORD wrote = 0;
        bool ok = WriteFile(h, data.data(), (DWORD)data.size(), &wrote, nullptr) && wrote == data.size();
        CloseHandle(h);
        if (!ok) {
            DeleteFileW(dst.c_str());
            break;
        }
        // 書いて終わりにせず、できたファイルを読み直して調べ直す
        newGuesses.clear();
        for (auto& f : moved)
            if (f.guess) newGuesses.insert(f.detail);
        return run(dst, "素材 " + std::to_string(moved.size()) + " 件をつなぎ直したコピーを作り、調べ直しました。届いたファイルはそのままです。\n\n");
    }
    show("コピーを作れませんでした。フォルダに書き込めるか確かめてください。\n\n" + shown);
}

// 実際に開き、本体が読み込んだ中身を一時ファイルに書き出させて、元と突き合わせる。
void openAndVerify() {
    std::wstring path = diagnosedPath;
    std::string beforeText = diagnosedText, afterText, error;
    // 調べたあとに差し替わったものを、調べたつもりで開かない
    if (!readFile(path, afterText) || afterText != beforeText)
        return run(path, "調べたあとにファイルが変わっていたので、開かずに調べ直しました。\n\n");
    if (!editHandle->open_project_file(path.c_str(), true) || lower(currentProject) != lower(path))
        return setBanner("開けませんでした（または取り消されました）", GRAY);
    v2ad::Project before, after;
    bool ok = readLive(afterText) && v2ad::parse(beforeText, before, error) &&
              v2ad::parse(afterText, after, error);
    EnableWindow(buttons[4], FALSE);  // もう開いている。この後の確認は「もう一度調べる」で
    if (!ok) return setBanner("開きましたが、確認できませんでした", AMBER);
    auto loss = v2ad::compareOpened(before, after);
    std::string count = std::to_string(loss.kept) + " / " + std::to_string(loss.objects);
    if (loss.lost.empty()) {
        if (stillMissing)
            setBanner("オブジェクト " + count + " 個、欠けはありませんでした\n足りないもの、確かめたいものが " + std::to_string(stillMissing) + " 件残っています", AMBER);
        else
            setBanner("開いた中身に、欠けは見つかりませんでした\nオブジェクト " + count + " 個を確認", GREEN);
        return show("開いた中身を、届いたファイルと突き合わせました。\nオブジェクト・エフェクト・設定・動き・フォント名は、すべて残っています。\n"
                    "素材やフォントの不足、逆再生のコマずれは、下の一覧を見てください。\n\n" + shown);
    }
    setBanner("開いた中身に、欠けがあります\n保存せずに閉じることをおすすめします", RED);
    std::string s = "開いた中身を、届いたファイルと突き合わせました（オブジェクト " + count + " 個）。\n";
    v2ad::section(s, "失われたもの", loss.lost, "");
    show(s + "\n" + shown);
}

void copyRequest(HWND hwnd) {
    std::wstring w = crlf(request);
    size_t bytes = (w.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!mem) return;
    memcpy(GlobalLock(mem), w.c_str(), bytes);
    GlobalUnlock(mem);
    // 他のアプリがクリップボードを使っている間は開けないので、少し待って試し直す
    bool open = false;
    for (int i = 0; i < 10 && !(open = OpenClipboard(hwnd)); i++) Sleep(30);
    if (open) {
        EmptyClipboard();
        if (SetClipboardData(CF_UNICODETEXT, mem)) mem = nullptr;
        CloseClipboard();
    }
    SetWindowTextW(buttons[3], mem ? L"もう一度押してください" : L"コピーしました");
    if (mem) GlobalFree(mem);
}

void layout(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int dpi = GetDpiForWindow(hwnd), pad = MulDiv(8, dpi, 96), h = MulDiv(28, dpi, 96), y = pad;
    int full = std::max(0, (int)rc.right - pad * 2), half = std::max(0, (full - pad / 2) / 2);
    auto pair = [&](HWND a, HWND b) {
        MoveWindow(a, pad, y, half, h, TRUE);
        MoveWindow(b, pad + full - half, y, half, h, TRUE);
        y += h + pad / 2;
    };
    pair(buttons[0], buttons[1]);
    MoveWindow(bannerBox, pad, y, full, h * 2, TRUE);
    y += h * 2 + pad / 2;
    int third = std::max(0, (full - pad) / 3);
    for (int i = 0; i < 3; i++) MoveWindow(buttons[i ? i + 1 : 5], pad + i * (third + pad / 2), y, third, h, TRUE);
    y += h + pad / 2;
    MoveWindow(buttons[4], pad, y, full, h, TRUE);
    y += h + pad / 2;
    MoveWindow(textBox, pad, y + pad / 2, std::max(0L, rc.right - pad * 2), std::max(0L, rc.bottom - y - pad * 3 / 2), TRUE);
}

bool command(HWND hwnd, int id) {
    if (!editHandle) return false;
    switch (id) {
        case ID_PICK: pick(hwnd); return true;
        case ID_CURRENT:
            if (currentProject.empty()) show("保存済みのプロジェクトが開かれていません。");
            else run(currentProject, "", true);
            return true;
        case ID_AGAIN:
            if (diagnosedPath.empty()) {  // 起動し直した直後は、前回の作品を調べる
                auto all = readHistory();
                if (!all.empty()) diagnosedPath = widen(all[0].last);
            }
            run(diagnosedPath, "", true);
            return true;
        case ID_REPAIR: writeRepaired(); return true;
        case ID_OPEN: openAndVerify(); return true;
        case ID_COPY: copyRequest(hwnd); return true;
    }
    return false;
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE: layout(hwnd); return 0;
        case WM_DRAWITEM: {
            auto* d = (DRAWITEMSTRUCT*)lp;
            if (d->hwndItem != bannerBox) break;
            wchar_t s[256];
            GetWindowTextW(bannerBox, s, 256);
            FillRect(d->hDC, &d->rcItem, bannerBrush);
            SelectObject(d->hDC, boldFont);
            SetTextColor(d->hDC, RGB(255, 255, 255));
            SetBkMode(d->hDC, TRANSPARENT);
            RECT box = d->rcItem, need = d->rcItem;
            DrawTextW(d->hDC, s, -1, &need, DT_CENTER | DT_CALCRECT | DT_NOPREFIX);
            box.top += std::max(0L, (box.bottom - box.top - (need.bottom - need.top)) / 2);
            DrawTextW(d->hDC, s, -1, &box, DT_CENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
            return TRUE;
        }
        case WM_COMMAND:
        {
            bool handled = true;
            if (!safely([&] { handled = command(hwnd, LOWORD(wp)); }))
                safely([] {
                    setBanner("チェックできませんでした", GRAY);
                    show("途中で問題が起きたため、やめました。届いたファイルは変えていません。\nファイルが大きすぎるか、壊れているのかもしれません。");
                });
            if (handled) return 0;
            break;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HWND child(HWND parent, LPCWSTR cls, LPCWSTR text, DWORD style, int id) {
    HWND h = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 0, 0, parent, (HMENU)(INT_PTR)id,
                             GetModuleHandleW(nullptr), nullptr);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    return h;
}

}  // namespace

static void registerPlugin(HOST_APP_TABLE* host);
EXTERN_C __declspec(dllexport) DWORD RequiredVersion() { return 2011000; }  // open_project_file と save_project_file がこの版から
EXTERN_C __declspec(dllexport) bool InitializePlugin(DWORD version) {
    hostVersion = version;
    return true;
}
EXTERN_C __declspec(dllexport) void UninitializePlugin() {
    for (HGDIOBJ o : {(HGDIOBJ)font, (HGDIOBJ)boldFont, (HGDIOBJ)bannerBrush})
        if (o) DeleteObject(o);
}
EXTERN_C __declspec(dllexport) COMMON_PLUGIN_TABLE* GetCommonPluginTable() { return &pluginTable; }

EXTERN_C __declspec(dllexport) void RegisterPlugin(HOST_APP_TABLE* host) {
    safely([&] { registerPlugin(host); });
}
static void registerPlugin(HOST_APP_TABLE* host) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof wc;
    wc.lpszClassName = L"v2ad_receive_check";
    wc.lpfnWndProc = wndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    if (!RegisterClassExW(&wc)) return;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, PLUGIN_NAME, WS_POPUP | WS_CLIPCHILDREN, 0, 0, 420, 600, nullptr, nullptr,
                                wc.hInstance, nullptr);
    if (!hwnd) return;

    NONCLIENTMETRICSW ncm = {};
    ncm.cbSize = sizeof ncm;
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0, GetDpiForWindow(hwnd));
    font = CreateFontIndirectW(&ncm.lfMessageFont);
    ncm.lfMessageFont.lfWeight = FW_BOLD;
    ncm.lfMessageFont.lfHeight = ncm.lfMessageFont.lfHeight * 5 / 4;
    boldFont = CreateFontIndirectW(&ncm.lfMessageFont);
    buttons[0] = child(hwnd, L"BUTTON", L"届いた .aup2 を調べる...", BS_PUSHBUTTON, ID_PICK);
    buttons[1] = child(hwnd, L"BUTTON", L"開いている作品を調べる", BS_PUSHBUTTON, ID_CURRENT);
    buttons[2] = child(hwnd, L"BUTTON", L"素材の場所を直す", BS_PUSHBUTTON | WS_DISABLED, ID_REPAIR);
    buttons[3] = child(hwnd, L"BUTTON", COPY_LABEL, BS_PUSHBUTTON | WS_DISABLED, ID_COPY);
    buttons[4] = child(hwnd, L"BUTTON", L"共有プロジェクトが開いて大丈夫か確かめる", BS_PUSHBUTTON | WS_DISABLED, ID_OPEN);
    buttons[5] = child(hwnd, L"BUTTON", L"もう一度調べる", BS_PUSHBUTTON | (readHistory().empty() ? WS_DISABLED : 0), ID_AGAIN);
    bannerBox = child(hwnd, L"STATIC", L"", SS_OWNERDRAW, ID_BANNER);
    SendMessageW(bannerBox, WM_SETFONT, (WPARAM)boldFont, TRUE);
    setBanner("届いた共有プロジェクトを、開く前にチェックします", GRAY);
    textBox = child(hwnd, L"EDIT", L"", WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, ID_TEXT);
    SendMessageW(textBox, EM_SETLIMITTEXT, 0, 0);
    show("届いた .aup2 を選ぶと、この環境に足りないエフェクト・素材・フォントを調べます。\n届いたファイルは書き換えません。");
    layout(hwnd);

    host->register_window_client(PLUGIN_NAME, hwnd);
    host->register_project_load_handler([](PROJECT_FILE* p) {
        LPCWSTR path = p->get_project_file_path();
        safely([&] { currentProject = path ? path : L""; });
    });
    host->register_project_save_handler([](PROJECT_FILE* p) {
        LPCWSTR path = p->get_project_file_path();
        safely([&] { if (path && *path) currentProject = path; });
    });
    editHandle = host->create_edit_handle();
}
