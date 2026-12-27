#pragma once
// Main-thread commands and prompts. Workers never access the book, API keys or UI controls.
namespace updates {
constexpr UINT finished = WM_APP + 85;
enum Choice { Check = 450, Auto, Notes };
constexpr int current = 6000000; // release major * 1,000,000 + minor * 1,000 + patch
constexpr auto zipName = "REIsaid-Memo-win64.zip";
constexpr auto repo = "https://github.com/chazenminor/REIsaid/releases/";
struct Release {
    string tag, sha;
    int version{};
    size_t bytes{};
    W versionString() const {
        return to_wstring(version / 1000000) + L"." + to_wstring(version / 1000 % 1000) + L"." +
               to_wstring(version % 1000);
    }
};
int parseVersion(const string &s) {
    if (!s.starts_with("memo-v") || s.size() > 64)
        return 0;
    size_t p = 6;
    int parts[3]{};
    for (int i = 0; i < 3; ++i) {
        auto start = p;
        while (p < s.size() && s[p] >= '0' && s[p] <= '9') {
            if (p - start >= 3)
                return 0;
            parts[i] = parts[i] * 10 + s[p++] - '0';
        }
        if (p == start)
            return 0;
        if (p == s.size() || s[p] == '-')
            break;
        if (s[p++] != '.' || i == 2)
            return 0;
    }
    if (p < s.size() &&
        (p + 1 == s.size() ||
         s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-", p) !=
             string::npos))
        return 0;
    return parts[0] * 1000000 + parts[1] * 1000 + parts[2];
}
Release parse(const J &j) {
    Release r;
    r.tag = j.at("tag_name").get<string>();
    r.version = parseVersion(r.tag);
    if (!r.version || j.at("draft") != false || j.at("prerelease") != false || !j.at("assets").is_array())
        throw runtime_error("Not a stable Memo release");
    for (auto &a : j.at("assets")) {
        if (a.at("name") != zipName)
            continue;
        auto digest = a.at("digest").get<string>();
        if (!r.sha.empty() || !digest.starts_with("sha256:") || digest.size() != 71 ||
            digest.find_first_not_of("0123456789abcdef", 7) != string::npos || a.at("state") != "uploaded" ||
            a.at("browser_download_url") != string(repo) + "download/" + r.tag + "/" + zipName)
            throw runtime_error("Bad asset metadata");
        r.sha = digest.substr(7);
        r.bytes = a.at("size").get<size_t>();
    }
    if (!r.bytes || r.bytes > 100 * 1024 * 1024)
        throw runtime_error("Missing package or too large");
    return r;
}
struct RateLimited : runtime_error {
    RateLimited() : runtime_error("Rate limit") {}
};
string get(const W &host, const W &path, size_t limit, bool redirect = false, bool tagOnly = false) {
    Net session{WinHttpOpen(L"REIsaid-Memo/6.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0)};
    if (!session.h)
        throw runtime_error("WinHTTP");
    WinHttpSetTimeouts(session.h, 5000, 7000, 12000, 20000);
    Net conn{WinHttpConnect(session.h, host.c_str(), 443, 0)};
    Net req{conn.h ? WinHttpOpenRequest(conn.h, L"GET", path.c_str(), nullptr, nullptr, nullptr,
                                        WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH)
                   : nullptr};
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER, status = 0, n = sizeof status;
    if (!req.h || !WinHttpSetOption(req.h, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof policy) ||
        !WinHttpSendRequest(req.h, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(req.h, nullptr) ||
        !WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status,
                             &n, nullptr))
        throw runtime_error("Request failed");
    if (host == L"api.github.com" && (status == 403 || status == 429))
        throw RateLimited{};
    if (redirect && (status == 302 || status == 307)) {
        wchar_t url[8192]{};
        n = sizeof url;
        if (!WinHttpQueryHeaders(req.h, WINHTTP_QUERY_LOCATION, nullptr, url, &n, nullptr))
            throw runtime_error("Redirect");
        W target = url;
        if (tagOnly) {
            string address = utf(target), prefix = string(repo) + "tag/";
            if (!address.starts_with(prefix))
                throw runtime_error("Tag redirect");
            return address.substr(prefix.size());
        }
        for (W cdn : {L"release-assets.githubusercontent.com", L"objects.githubusercontent.com"}) {
            auto prefix = L"https://" + cdn;
            if (target.starts_with(prefix + L"/"))
                return get(cdn, target.substr(prefix.size()), limit);
        }
        throw runtime_error("Unexpected host");
    }
    if (status != 200 || tagOnly)
        throw runtime_error(utf(host) + " HTTP " + to_string(status));
    string data;
    char buf[32768];
    for (;;) {
        if (!WinHttpReadData(req.h, buf, sizeof buf, &n) || data.size() + n > limit)
            throw runtime_error("Read failed");
        if (!n)
            return data;
        data.append(buf, n);
    }
}
string checksum(const string &data) {
    BYTE hash[32]{};
    DWORD len = sizeof hash;
    if (!CryptHashCertificate2(L"SHA256", 0, nullptr, (const BYTE *)data.data(), DWORD(data.size()), hash,
                               &len) ||
        len != 32)
        throw runtime_error("Hash");
    string result;
    for (auto b : hash) {
        const char *digits = "0123456789abcdef";
        result += digits[b >> 4];
        result += digits[b & 15];
    }
    return result;
}
string sumFile(string line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
        line.pop_back();
    if (line.size() != 66 + strlen(zipName) || line.substr(66) != zipName ||
        (line.substr(64, 2) != " *" && line.substr(64, 2) != "  ") ||
        line.substr(0, 64).find_first_not_of("0123456789abcdefABCDEF") != string::npos)
        throw runtime_error("Invalid checksum file");
    return utf(lower(wide(line.substr(0, 64))));
}
W assetPath(const Release &r) {
    return L"/chazenminor/REIsaid/releases/download/" + wide(r.tag) + L"/";
}
Release fromPage() {
    Release r;
    r.tag = get(L"github.com", L"/chazenminor/REIsaid/releases/latest", 0, true, true);
    r.version = parseVersion(r.tag);
    if (!r.version)
        throw runtime_error("Bad release tag");
    r.sha = sumFile(get(L"github.com", assetPath(r) + L"SHA256SUMS.txt", 4096, true));
    return r;
}
Release latest() {
    try {
        return parse(
            J::parse(get(L"api.github.com", L"/repos/chazenminor/REIsaid/releases/latest", 1024 * 1024)));
    } catch (const RateLimited &) {
        return fromPage();
    }
}
bool matches(const Release &r, const string &data) {
    return !data.empty() && (!r.bytes || data.size() == r.bytes) && checksum(data) == r.sha;
}
string verified(const Release &r) {
    auto data = get(L"github.com", assetPath(r) + wide(zipName), r.bytes ? r.bytes : 100 * 1024 * 1024, true);
    if (!matches(r, data))
        throw runtime_error("Integrity");
    return data;
}
// Network-only smoke test: never stages or executes the downloaded bytes.
int probe(bool page = false) {
    try {
        auto r = page ? fromPage() : latest();
        auto data = verified(r);
        ofstream("update-probe.log") << r.tag << " " << data.size() << " " << r.sha << endl;
        return 0;
    } catch (const exception &e) {
        ofstream("update-probe.log") << e.what() << endl;
        return 1;
    }
}
struct Stage {
    fs::path dir;
    HANDLE process{};
    bool signal(const wchar_t *name) const {
        if (!process || WaitForSingleObject(process, 0) != WAIT_TIMEOUT)
            return false;
        ofstream f(dir / name);
        f << "1";
        f.close();
        return bool(f);
    }
    void release(bool cancel) {
        if (cancel)
            signal(L"cancel");
        if (process)
            CloseHandle(process);
        process = nullptr;
    }
};
// Pass only numeric values and a lowercase hexadecimal digest to the bundled installer.
// All filenames are fixed. PowerShell runs without profiles, elevation or an execution-policy override.
Stage prepare(const Release &r, const string &data) {
    wchar_t exe[32768]{}, system[MAX_PATH]{}, id[40]{};
    GUID guid{};
    if (!GetModuleFileNameW(nullptr, exe, size(exe)) || !GetSystemDirectoryW(system, size(system)) ||
        FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, id, size(id)) ||
        lower(fs::path(exe).filename().wstring()) != L"reisaid.exe")
        throw runtime_error("Installation path");
    W token;
    for (auto c : W(id))
        if (iswxdigit(c))
            token += c;
    Stage stage{fs::path(exe).parent_path() / (L".rei-update-" + token)};
    if (!fs::create_directory(stage.dir))
        throw runtime_error("Staging");
    try {
        ofstream f(stage.dir / L"package.zip", ios::binary);
        f.write(data.data(), data.size());
        f.close();
        if (!f)
            throw runtime_error("Disk");
        auto mod = GetModuleHandleW(nullptr);
        auto res = FindResourceW(mod, MAKEINTRESOURCEW(402), RT_RCDATA);
        auto ptr = res ? (const char *)LockResource(LoadResource(mod, res)) : nullptr;
        if (!ptr)
            throw runtime_error("Installer missing");
        W script = wide(string(ptr, SizeofResource(mod, res)));
        auto ps = fs::path(system) / L"WindowsPowerShell" / L"v1.0" / L"powershell.exe";
        W line = L"\"" + ps.wstring() + L"\" -NoLogo -NoProfile -NonInteractive -Command \"& {\n" + script +
                 L"\n} " + to_wstring(GetCurrentProcessId()) + L" '" + wide(r.sha) + L"' '" +
                 r.versionString() + L"'\"";
        STARTUPINFOW si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(ps.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                            stage.dir.c_str(), &si, &pi))
            throw runtime_error("PowerShell");
        CloseHandle(pi.hThread);
        stage.process = pi.hProcess;
        auto limit = GetTickCount64() + 45000;
        while (GetTickCount64() < limit && WaitForSingleObject(stage.process, 100) == WAIT_TIMEOUT) {
            if (fs::exists(stage.dir / L"ready"))
                return stage;
        }
        throw runtime_error("Package preparation");
    } catch (...) {
        stage.release(true);
        if (!stage.dir.empty()) {
            error_code ignored;
            fs::remove(stage.dir / L"package.zip", ignored);
            fs::remove(stage.dir, ignored);
        }
        throw;
    }
}
bool busy = false, quiet = false, downloading = false;
atomic<bool> received = false;
Release offer;
Stage staged;
W problem;
void start(bool automatic, Release requested = {}) {
    if (busy)
        return;
    quiet = automatic;
    busy = true;
    downloading = requested.version > current;
    problem.clear();
    bool download = downloading;
    if (!quiet)
        tip(download ? L"正在下载并校验，安装前会再次确认。" : L"正在检查 GitHub 正式版本…");
    try {
        thread([download, r = std::move(requested)]() mutable {
            try {
                if (download)
                    staged = prepare(r, verified(r));
                else
                    r = latest();
                offer = std::move(r);
            } catch (...) {
                problem = download ? L"下载、校验或准备安装失败。请检查网络、版本信息、PowerShell "
                                     L"和目录写入权限。原程序未更改。"
                                   : L"暂时无法获取正式版本信息。请检查网络，或稍后再试。";
            }
            received.store(true);
            PostMessageW(mainWin, finished, 0, 0);
        }).detach();
    } catch (...) {
        busy = false;
        tip(L"无法启动版本检查。");
    }
}
constexpr auto title = L"零语 Memo · 版本更新";
void complete() {
    if (!received.exchange(false))
        return;
    if (!problem.empty()) {
        if (!quiet)
            MessageBoxW(mainWin, problem.c_str(), title, MB_ICONWARNING);
    } else if (!downloading) {
        if (offer.version <= current) {
            if (!quiet)
                MessageBoxW(mainWin,
                            (L"无需更新。当前版本 " + Release{"", "", current, 0}.versionString() +
                             L"。\n线上正式版 " + offer.versionString())
                                .c_str(),
                            title, MB_ICONINFORMATION);
        } else if (quiet) {
            if (memo::book.checkUpdates)
                tip(L"发现零语 Memo " + offer.versionString() + L"，请到「版本更新」查看。");
        } else {
            auto prompt = L"发现新版本 " + offer.versionString() +
                          L"。\n从 chazenminor/REIsaid 下载并校验更新包？\n安装前会再次确认。";
            if (MessageBoxW(mainWin, prompt.c_str(), title, MB_YESNO | MB_DEFBUTTON2) == IDYES) {
                busy = false;
                start(false, offer);
                return;
            }
        }
    } else {
        auto prompt = L"版本 " + offer.versionString() +
                      L" 已通过 SHA-256 和程序版本检查。\n立即安装并重启零语？\n仅替换 "
                      L"REIsaid.exe，保留当前程序备份、个人配置和便签。";
        if (MessageBoxW(mainWin, prompt.c_str(), title, MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) ==
            IDYES) {
            if (IsWindowVisible(settings) || IsWindowVisible(overlay) || hud::active(state) ||
                memo::ringing >= 0 || memo::hasDraft() || memo::book.recovery || !memo::flush()) {
                MessageBoxW(mainWin, L"请先处理草稿、提醒、翻译或设置并确认便签已保存，再重新检查更新。",
                            title, MB_ICONINFORMATION);
            } else if (staged.signal(L"install")) {
                staged.release(false);
                PostQuitMessage(0);
                return;
            } else
                MessageBoxW(mainWin, L"无法开始安装，当前版本保持不变。", title, MB_ICONWARNING);
        }
        staged.release(true);
    }
    busy = false;
}
void append(HMENU menu) {
    auto sub = CreatePopupMenu();
    AppendMenuW(sub, MF_GRAYED, 0, (L"零语 Memo   " + Release{"", "", current, 0}.versionString()).c_str());
    AppendMenuW(sub, MF_STRING | (busy ? MF_GRAYED : 0), Check,
                busy ? (downloading ? L"正在下载与校验…" : L"正在检查…") : L"立即检查更新…");
    AppendMenuW(sub, MF_STRING | (memo::book.checkUpdates ? MF_CHECKED : 0), Auto,
                L"启动时检查新版（仅通知）");
    AppendMenuW(sub, MF_STRING, Notes, L"查看 GitHub 发布说明");
    AppendMenuW(menu, MF_POPUP, UINT_PTR(sub), L"版本更新");
}
bool handle(int id) {
    if (id == Auto) {
        auto next = memo::book;
        next.checkUpdates = !next.checkUpdates;
        memo::commit(std::move(next), mainWin);
    } else if (id == Check)
        start(false);
    else if (id == Notes)
        ShellExecuteW(nullptr, L"open", L"https://github.com/chazenminor/REIsaid/releases/latest", nullptr,
                      nullptr, SW_SHOWNORMAL);
    else
        return false;
    return true;
}
} // namespace updates
