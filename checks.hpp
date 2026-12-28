// Drive only the dialogs owned by the test windows on this UI thread.
bool viewedWhileWriting = false;
#include "memo_checks.hpp"
void CALLBACK answerMemoDialog(HWND, UINT, UINT_PTR timer, DWORD) {
    HWND dialog = nullptr;
    EnumThreadWindows(GetCurrentThreadId(), [](HWND h, LPARAM p) -> BOOL {
        auto owner = GetWindow(h, GW_OWNER);
        wchar_t cls[32]{};
        GetClassNameW(h, cls, 32);
        if (IsWindowVisible(h) && !wcscmp(cls, L"#32770") &&
            (owner == memo::alert || owner == memo::board || owner == memo::editor)) {
            *reinterpret_cast<HWND *>(p) = h;
            return FALSE;
        }
        return TRUE;
    }, LPARAM(&dialog));
    if (!dialog) return;
    HWND owner = GetWindow(dialog, GW_OWNER);
    if (owner == memo::alert) {
        KillTimer(nullptr, timer);
        viewedWhileWriting = FindWindowExW(dialog, nullptr, L"Static", L"复查") != nullptr;
        PostMessageW(dialog, WM_CLOSE, 0, 0);
        return;
    }
    if (!GetDlgItem(dialog, IDYES)) return;
    if (owner != memo::board && owner != memo::editor) return;
    KillTimer(nullptr, timer);
    if (owner == memo::board)
        SendMessageW(memo::item(memo::Submit), BM_CLICK, 0, 0);
    PostMessageW(dialog, WM_COMMAND, owner == memo::board ? IDYES : IDNO, 0);
}

bool spin(auto ready) {
    for (int retry = 0; retry < 300; retry++) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (ready()) return true;
        Sleep(10);
    }
    return false;
}
int checks(W args) {
    ofstream log("checks.log");
    int bad = 0;
    auto check = [&](bool ok, string name) {
        log << (ok ? "PASS " : "FAIL ") << name << endl;
        if (!ok)
            bad++;
    };
    {
        using namespace updates;
        check(parseVersion("memo-v5-snow")<updates::current && parseVersion("memo-v6")==parseVersion("memo-v6.0.0") &&
            parseVersion("memo-v6.0.1")<updates::current && parseVersion("memo-v6.1.0")==updates::current &&
            parseVersion("memo-v6.1.1")>updates::current && parseVersion("memo-v10-ice")>updates::current &&
            !parseVersion("memo-v7/../") && !parseVersion("memo-v8.2.") && !parseVersion("memo-v1000"),
            "Memo update release ordering and tag validation");
        const string hash="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
        J asset={{"name",zipName},{"state","uploaded"},{"size",3},{"digest","sha256:"+hash},
            {"browser_download_url",string(repo)+"download/memo-v7/"+zipName}};
        J release={{"tag_name","memo-v7"},{"draft",false},{"prerelease",false},{"assets",J::array({asset})}};
        auto r=updates::parse(release);
        check(matches(r,"abc") && !matches(r,"abd") && !matches(r,"abcx"),"Memo update authentic size and SHA-256 mismatch");
        auto reject=[](J j){try{updates::parse(j);return false;}catch(...){return true;}};
        auto changed=release; changed["prerelease"]=true;
        check(reject(changed),"Memo update excludes prereleases");
        changed=release; changed["assets"][0]["browser_download_url"]="https://example.com/REIsaid-Memo-win64.zip";
        check(reject(changed),"Memo update rejects other download locations");
        changed=release; changed["assets"][0]["digest"]=nullptr;
        check(reject(changed),"Memo update requires digest");
        changed=release; changed["assets"].push_back(asset);
        check(reject(changed),"Memo update ambiguous asset rejected");
        bool invalid=false;
        try{sumFile(hash+" *Other.zip");}catch(...){invalid=true;}
        check(invalid && sumFile(hash+" *"+zipName+"\r\n")==hash,"Memo rate-limit fallback binds checksum to exact filename");
    }
    setField(1, L"https://example.org/v1");
    setField(2, L"not-a-key");
    setField(3, L"text");
    setField(4, L"vision");
    check(get(1) == L"https://example.org/v1" && get(2) == L"not-a-key" && get(3) == L"text" &&
              get(4) == L"vision",
          "settings read/write");
    check((GetWindowLongW(field(2), GWL_STYLE) & ES_PASSWORD) != 0, "masked key");
    check(!appsLoaded && !appPage && !IsWindowVisible(field(10)), "no discovery on model page");
    check(validateEndpoint(L"https://example.org/v1", L"").empty() &&
          validateEndpoint(L"http://127.0.0.1:11434/v1", L"").empty() &&
          !validateEndpoint(L"http://example.org/v1", L"").empty() &&
          !validateEndpoint(L"https://example.org/?secret=1", L"").empty() &&
          !validateEndpoint(L"https://example.org/v1", L"a\nb").empty(), "endpoint validation");
    fillModels({L"a", L"b"});
    check(get(3) == L"text" && get(4) == L"vision" && SendMessageW(field(4), CB_GETCOUNT, 0, 0) == 2,
          "editable model lists preserve user IDs");
    auto stale = checkId;
    setField(1, L"https://other.example.org/v1");
    SendMessageW(settings, connectionMessage, stale, (LPARAM)new ModelList{L"stale", {L"wrong-model"}});
    check(get(40) != L"stale" && !SendMessageW(field(3), CB_GETCOUNT, 0, 0), "reject stale model list");
    // Exercise the real Windows accessibility provider on our own controls only.
    SetWindowPos(settings, HWND_BOTTOM, -30000, -30000, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE | SWP_SHOWWINDOW);
    LoadLibraryW(L"msftedit.dll");
    HWND sample = CreateWindowExW(0, L"RICHEDIT50W", L"Gene expression increased.",
                                  WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_NOHIDESEL, 2, 2, 480, 50,
                                  settings, nullptr, GetModuleHandleW(nullptr), nullptr);
    // Keep the off-screen fixture independent of desktop focus changes.
    SendMessageW(sample, EM_SETSEL, 5, 15);
    atomic_bool done = false;
    bool protectedInput = false;
    W picked;
    Job selectedJob;
    thread probe([&] {
        Apartment com;
        ComPtr<IUIAutomation> ui;
        if (SUCCEEDED(
                CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&ui)))) {
            ComPtr<IUIAutomationElement> key, edit;
            BOOL flag = FALSE;
            if (SUCCEEDED(ui->ElementFromHandle(field(2), &key)) && key &&
                SUCCEEDED(key->get_CurrentIsPassword(&flag)))
                protectedInput = flag;
            ComPtr<IUIAutomationTextPattern> pat;
            ComPtr<IUIAutomationTextRangeArray> selections;
            ComPtr<IUIAutomationTextRange> selectedRange;
            if (SUCCEEDED(ui->ElementFromHandle(sample, &edit)) && edit &&
                SUCCEEDED(edit->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&pat))) && pat &&
                SUCCEEDED(pat->GetSelection(&selections)) && selections &&
                SUCCEEDED(selections->GetElement(0, &selectedRange)) && selectedRange)
                picked = rangeText(selectedRange.Get(), 128);
            if (edit)
                readSelection(edit.Get(), selectedJob);
            if (picked != L"expression")
                log << "provider " << (bool)edit << " pattern " << (bool)pat << " ranges " << (bool)selections
                    << " text=" << utf(picked) << endl;
        }
        done = true;
    });
    while (!done) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(5);
    }
    probe.join();
    check(protectedInput, "UIA password flag");
    check(picked == L"expression", "UIA RichEdit selection");
    check(selectedJob.text == L"expression", "readSelection through Windows UIA");
    check(documentCandidate(UIA_HyperlinkControlTypeId) && documentCandidate(UIA_TextControlTypeId) &&
              !documentCandidate(UIA_EditControlTypeId) && !documentCandidate(UIA_WindowControlTypeId),
          "bounded PDF document lookup candidates");
    check(primaryFormat(CF_HDROP) && backupFormat(CF_HDROP) && !imageFormat(CF_HDROP),
          "file list preserved as opaque block");
    check(backupFormat(RegisterClipboardFormatW(L"WeChat_RichEdit_Format")) &&
              backupFormat(RegisterClipboardFormatW(L"QQ_Unicode_RichEdit_Format")) &&
              backupFormat(RegisterClipboardFormatW(L"x-application-mimetype-xwechat")) &&
              !backupFormat(RegisterClipboardFormatW(L"UnknownTestObject")),
          "messaging clipboard metadata only");
    phase = Phase::Notice;
    check(speaker() == L"绫波丽说", "speaker retained in notice");
    phase = Phase::Answer;
    active.example = true;
    check(speaker() == L"绫波丽举例说", "example speaker");
    active = {};
    W synthetic = L"c:\\examples\\sample.exe";
    draft.apps[synthetic] = {true, false, true};
    addPath(synthetic);
    choose(0);
    check(SendMessageW(field(10), CB_GETCURSEL, 0, 0) == 0 && !IsDlgButtonChecked(settings, 20) &&
              !IsDlgButtonChecked(settings, 21),
          "application exception unchecked");
    CheckDlgButton(settings, 22, BST_UNCHECKED);
    updateRule();
    check(!draft.apps.at(synthetic).copy, "disable fallback");
    check(baseURL(L"https://example.org/") == L"https://example.org/v1" &&
              baseURL(L"https://example.org/v1/chat/completions") == L"https://example.org/v1",
          "base URL normalization");
    check(appName(L"d:\\tools\\craft\\pdf\\pdfcraft.exe") == L"PdfCraft" && appName(L"craft.exe") == L"Craft",
          "distinct Craft applications");
    Config installed;
    discover(installed);
    for (const auto &[path, r] : installed.apps)
        log << "FOUND " << utf(appName(path)) << endl;
    check(
        all_of(installed.apps.begin(), installed.apps.end(), [](auto &item) { return item.second.enabled; }),
        "discovered apps inherit global selection");
    if (!installed.apps.empty()) {
        auto &rule = installed.apps.begin()->second;
        rule = {true, false, false};
        discover(installed);
        check(rule.enabled && !rule.context && !rule.copy, "discovery preserves rules");
    }
    home = fs::temp_directory_path() /
           (L"REIsaidTest-" + to_wstring(GetCurrentProcessId()) + L"-" + to_wstring(GetTickCount64()));
    draft.key = L"not-a-real-test-key";
    draft.model = L"unit-test";
    for (int i = 0; i < portraitCount; ++i) {
        UINT w = 0, h = 0;
        auto p = portraitPixels(i);
        check(p && SUCCEEDED(p->GetSize(&w, &h)) && w == h && w >= 78, "portrait resource " + to_string(i));
        if (i >= smallPortraitCount) {
            auto print = galleryPixels(i);
            check(print && SUCCEEDED(print->GetSize(&w, &h)) && w == 768 && h == 768,
                  "HD frame " + to_string(i));
        }
    }
    check(cfg.rotatePortrait && cfg.portrait == 0, "new profile rotates from the first portrait");
    check(cycleSeconds[intervalIndex(J::object())] == 10 && cycleSeconds[intervalIndex(J{{"interval",0}})] == 30 &&
          cycleSeconds[intervalIndex(J{{"interval",3}})] == 600 && cycleSeconds[intervalIndex(J{{"cycleSeconds",5}})] == 5,
          "fast cycle default and legacy interval migration");
    cfg.frame = 4;
    check(nextPortrait() == smallPortraitCount, "large frame skips legacy thumbnails");
    cfg.portrait = portraitCount - 1;
    SendMessageW(mainWin, WM_TIMER, portraitTimer, 0);
    check(cfg.portrait == smallPortraitCount && draft.portrait == smallPortraitCount, "HD gallery timer wraps");
    cfg.frame = 0;
    switchPortrait(portraitCount - 1, true, true);
    SendMessageW(mainWin, WM_TIMER, portraitTimer, 0);
    check(cfg.portrait == 0 && draft.portrait == 0 && readConfig().portrait == portraitCount - 1,
          "rotation wraps, updates open settings and does not write to disk");
    switchPortrait(3, false, true);
    SendMessageW(mainWin, WM_TIMER, portraitTimer, 0);
    check(!readConfig().rotatePortrait && cfg.portrait == 3 && draft.portrait == 3,
          "manual portrait stays fixed after stale timer");
    draft.motion = false;
    draft.portrait = 2;
    draft.frame = 2;
    draft.interval = 1;
    draft.album = L"C:\\fixture\\pictures";
    draft.effort = 3;
    draft.deepEffort = 5;
    save(draft);
    auto saved = readConfig();
    check(saved.album == draft.album && saved.frame == 2 && saved.interval == 1 && saved.effort == 3 &&
          saved.deepEffort == 5, "album, size, interval and reasoning persistence");
    check(effortIndex("unknown") == 0 && effortIndex("none") == 1, "unknown effort falls back to default");
    check(!saved.motion, "motion preference roundtrip");
    check(tray.hIcon != nullptr, "REIsaid icon resource");
    check(trayResource(State::Ready) == 1 && trayResource(State::Skipped) == 1 &&
              trayResource(State::Reading) == 2 && trayResource(State::Sending) == 2 &&
              trayResource(State::Done) == 3 && trayResource(State::Failed) == 4,
          "tray state mapping");
    set<HICON> icons;
    for (int i = 1; i <= 4; ++i) {
        auto icon = trayIcon(i);
        check(icon && icons.insert(icon).second && icon == trayIcon(i),
              "distinct shared tray icon " + to_string(i));
    }
    for (int size : {16, 20, 24, 32, 40, 48, 64, 96, 128, 256}) {
        auto icon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, size, size, 0);
        ICONINFO info{};
        BITMAP bmp{};
        check(icon && GetIconInfo(icon, &info) && GetObjectW(info.hbmColor, sizeof bmp, &bmp) &&
                  bmp.bmWidth == size && bmp.bmHeight == size, "app icon size " + to_string(size));
        if (info.hbmColor) DeleteObject(info.hbmColor);
        if (info.hbmMask) DeleteObject(info.hbmMask);
        if (icon) DestroyIcon(icon);
    }
    check(rise(0) > rise(80) && rise(80) > 0 && rise(160) == 0, "reply transition timing");
    check(saved.portrait == 2, "portrait choice saved");
    check(saved.key == draft.key && saved.model == draft.model && saved.apps.at(synthetic).enabled &&
              !saved.apps.at(synthetic).copy,
          "configuration roundtrip");
    check(saved.allows(L"c:\\new-reader.exe") && saved.allows(synthetic) && !saved.allows(L""),
          "global auto covers unregistered apps");
    check(!Rule{}.context && Rule{}.copy, "new app selected text only");
    CheckDlgButton(settings, 20, BST_CHECKED);
    updateRule();
    save(draft);
    auto excluded = readConfig();
    check(!excluded.allows(synthetic) && excluded.allows(L"other.exe"), "per-app exception persisted");
    J legacy;
    {
        ifstream file(home / L"settings.json");
        file >> legacy;
    }
    for (auto fieldName : {"frame", "album", "cycleSeconds", "effort", "deepEffort"}) legacy.erase(fieldName);
    legacy.erase("portraitIndex");
    legacy.erase("rotatePortrait");
    legacy["portrait"] = 2;
    legacy.erase("automatic");
    legacy["apps"][utf(synthetic)] = {false, true, false};
    legacy["apps"]["reader.exe"] = {true, true, true};
    {
        ofstream file(home / L"settings.json");
        file << legacy;
    }
    cfg = readConfig();
    check(cfg.rotatePortrait && cfg.portrait == 0 && !cfg.frame && cfg.album.empty() &&
          !cfg.effort && !cfg.deepEffort, "legacy settings preserve default request behavior");
    check(cfg.allows(synthetic) && !cfg.apps.at(synthetic).context && !cfg.apps.at(synthetic).copy &&
              cfg.apps.at(L"reader.exe").context,
          "legacy discovery migration keeps copy opt-out and existing context");
    SendMessageW(mainWin, WM_HOTKEY, 3, 0);
    check(!cfg.allows(L"reader.exe") && !cfg.allows(L"new.exe") && !readConfig().automatic,
          "Alt P pauses globally and saves");
    SendMessageW(mainWin, WM_HOTKEY, 3, 0);
    check(cfg.allows(L"reader.exe") && cfg.allows(L"new.exe") && readConfig().automatic,
          "Alt P resumes globally");
    quitSettings();
    editSettings();
    check(!appsLoaded && !IsWindowVisible(field(10)) && IsWindowVisible(field(3)),
          "open model page without application enumeration");
    fillModels({L"a-model", L"b-model"});
    SendMessageW(field(3), CB_SETCURSEL, 1, 0);
    setField(4, L"");
    SendMessageW(field(5), CB_SETCURSEL, 3, 0);
    SendMessageW(field(6), CB_SETCURSEL, 5, 0);
    SendMessageW(settings, WM_COMMAND, 30, (LPARAM)field(30));
    auto uiSaved = readConfig();
    check(uiSaved.model == L"b-model" && uiSaved.vision.empty() && uiSaved.effort == 3 && uiSaved.deepEffort == 5 &&
          uiSaved.apps.at(L"reader.exe").context && !uiSaved.apps.at(synthetic).copy && get(2).empty(),
          "saving model selection preserves app rules and clears hidden password");
    cfg = {};
    check(!autoCopySafe(L"windowsterminal.exe", UIA_DocumentControlTypeId) &&
              !autoCopySafe(L"test.exe", UIA_ButtonControlTypeId) &&
              autoCopySafe(L"reader.exe", UIA_DocumentControlTypeId),
          "no automatic copy in terminal and buttons");
    check(sensitiveSelection(L"Bearer abcdefghijklmnopqrstuvwxyz") &&
              !sensitiveSelection(L"risk-factor expression in groups"),
          "sensitive selection heuristic");
    {
        notes::Note note{L"Selection `\n```",
                         {L"中文译文", LR"(理解 \(x_i\) 和 \[\frac{1}{n}\sum_i x_i\] 的关系。)", L"示例"},
                         1};
        W single = notes::render(note, {});
        check(single.find(L"## 解读") != W::npos && single.find(L"中文译文") == W::npos &&
                  single.find(L"Selection") == W::npos && single.find(L"示例") == W::npos,
              "export only current reply by default");
        check(single.find(L"$x_i$") != W::npos &&
                  single.find(L"\n\n$$\n\\frac{1}{n}\\sum_i x_i\n$$\n\n") != W::npos,
              "markdown inline and display math");
        W combined = notes::render(note, {true, true});
        check(combined.find(L"````text\nSelection") != W::npos &&
                  combined.find(L"中文译文") < combined.find(L"## 解读") &&
                  combined.find(L"## 解读") < combined.find(L"示例"),
              "export original fenced and all answers in order");
        W literal = LR"(`\(code\)` $x$ \[unfinished)";
        check(notes::markdownBody(literal) == literal,
              "preserve code, dollar math and incomplete delimiters");
        fs::path path = home / L"中文笔记.md";
        check(notes::validTarget(notes::suggestedName()) && !notes::validTarget(L"notes.md.txt") &&
                  !notes::validTarget(L"test:ads.md"),
              "Markdown-only filename");
        check(notes::markdownPath(L"我的笔记") == L"我的笔记.md" &&
                  notes::markdownPath(L"draft.MD") == L"draft.MD" &&
                  notes::markdownPath(L"notes.v2") == L"notes.v2.md",
              "automatic Markdown extension");
        DWORD problem = 0;
        check(!notes::writeNote(home / L"missing" / L"note.md", single, &problem) &&
                  problem == ERROR_PATH_NOT_FOUND && !notes::failureMessage(problem).empty(),
              "save error carries Windows reason");
        auto readFile = [&]() {
            ifstream src(path, ios::binary);
            return string(istreambuf_iterator<char>(src), {});
        };
        check(notes::writeNote(path, single) && readFile() == utf(single), "UTF-8 note on Chinese path");
        check(!notes::writeNote(path, combined, &problem, false) && readFile() == utf(single),
              "unconfirmed overwrite rejected");
        HANDLE lockFile =
            CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        bool blocked = lockFile != INVALID_HANDLE_VALUE && !notes::writeNote(path, combined);
        if (lockFile != INVALID_HANDLE_VALUE)
            CloseHandle(lockFile);
        check(blocked && readFile() == utf(single), "failed replacement leaves original note intact");
        check(notes::writeNote(path, combined) && readFile() == utf(combined), "replace complete Markdown");
        fs::remove(path);
        ComPtr<IFileSaveDialog> dialog;
        ComPtr<IFileDialogCustomize> controls;
        bool ready = SUCCEEDED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER,
                                                IID_PPV_ARGS(&dialog))) &&
                     SUCCEEDED(notes::prepare(dialog.Get(), note, &controls));
        check(ready && !notes::chosen(controls.Get(), note).combine &&
                  !notes::chosen(controls.Get(), note).includeOriginal,
              "native save dialog defaults");
        check(ready && SUCCEEDED(controls->SetCheckButtonState(notes::mergeId, TRUE)) &&
                  SUCCEEDED(controls->SetCheckButtonState(notes::sourceId, TRUE)) &&
                  notes::chosen(controls.Get(), note).combine &&
                  notes::chosen(controls.Get(), note).includeOriginal,
              "native save dialog export options");
    }
    fs::remove(home / L"settings.json");
    {
        using namespace memo;
        check(!readConfig().automatic && readBook().tasks.empty(), "Memo starts offline with no tasks");
        {
            ofstream(home / L"memo.json") << R"({"version":1,"note":"legacy","top":true,"x":3,"y":4,"tasks":[{"title":"old","due":0,"done":false,"acknowledged":false}]})";
            auto logbook = readBook();
            check(logbook.note == L"legacy" && logbook.top && logbook.tasks[0].title == L"old" &&
                  logbook.journal.empty(), "Memo upgrades v1 without fabricating history");
            auto before = minute({2026, 5, 0, 15, 23, 59, 0, 0});
            auto after = before + 60;
            record(logbook, L"便签快照", L"first", {}, before);
            record(logbook, L"便签快照", L"final", {}, before);
            record(logbook, L"速记", L"清单\r\n# literal", "saved", before);
            record(logbook, L"便签快照", L"tomorrow", {}, after);
            check(writeBook(logbook), "Memo saves two days in one transaction");
            auto loaded = readBook();
            check(loaded.journal.size() == 3 && loaded.journal[0].text == L"final" &&
                  loaded.journal[1].reply == logbook.journal[1].reply &&
                  loaded.journal[2].when == L"2026-05-16  00:00", "Memo midnight and daily snapshot coalescing");
            check(adjacentDay(loaded, L"2026-05-16", -1, L"2026-05-19") == L"2026-05-15" &&
                  adjacentDay(loaded, L"2026-05-16", 1, L"2026-05-19") == L"2026-05-19",
                  "Memo navigation skips empty days but includes today");
            W md = journalMarkdown(loaded, L"2026-05-15");
            auto path = home / L"daily.md";
            check(notes::writeNote(path, md) && md.find(L"23:59") != W::npos &&
                  md.find(L"    # literal") != W::npos && md.find(L"tomorrow") == W::npos &&
                  md.find(L"绫波丽") != W::npos, "Memo Markdown contains only selected day and literal multiline text");
            fs::remove(path);
            fs::create_directory(home / L"memo.tmp");
            record(loaded, L"速记", L"must not persist", "saved", after);
            check(!writeBook(loaded) && readBook().journal.size() == 3, "Memo failed save publishes no ghost events");
            fs::remove(home / L"memo.tmp");
            fs::remove(home / L"memo.json");
            auto lines = rei::parse("night=a\nnight=b\n# comment\nbad\nempty= \n");
            check(lines.size() == 1 && lines.at("night").size() == 2 && rei::load().size() >= 28 &&
                  !rei::greeting(localTime(before)).empty() && !rei::greeting(localTime(before - 12*3600)).empty(),
                  "Memo embedded dialogue, local overrides and time slots");
        }
        {
            auto morning = minute({2028, 3, 0, 1, 8, 0, 0, 0});
            auto yesterday = minute({2028, 2, 0, 29, 23, 0, 0, 0});
            Book b;
            b.tasks = {{L"晚一点", morning+7200}, {L"已完成", morning, true}, {L"待续"},
                       {L"昨日已读", yesterday, false, true}, {L"先做这件", morning+60},
                       {L"未来", morning+86400}, {L"旧版未定时"}};
            b.tasks[2].createdDay = b.tasks[5].createdDay = L"2028-02-29";
            auto plan = summarize(b, morning);
            check(plan.today == vector<int>{4,0} && plan.yesterday == vector<int>{3,2},
                  "Memo leap day carryover excludes completed, rescheduled and unknown dates");
            check(briefTitle(b.tasks[4]) == L"08:01  先做这件" && briefTitle(Task{L"原文\r\n下一行"}) == L"未定时  原文",
                  "Memo agenda includes reminder time and first line only");
            check(visit(b, plan, morning) == "carry" && writeBook(b), "Memo yesterday prompt on first morning visit");
            auto restored = readBook();
            check(restored.tasks[2].createdDay == L"2028-02-29" && restored.lastActive == morning &&
                  visit(restored, plan, morning+60).empty() && restored.journal.empty(),
                  "Memo restart neither repeats morning briefing nor creates a journal entry");
            record(restored, L"提醒", L"自动提醒", "remind", morning + 4*3600);
            check(visit(restored, plan, morning+5*3600) == "return" && visit(restored, plan, morning+5*3600+1).empty(),
                  "Memo passive reminder does not mask return after four hours");
            auto jan = minute({2027, 1, 0, 1, 5, 0, 0, 0});
            Book days;
            for (WORD d = 25; d <= 31; ++d) {
                auto at = minute({2026, 12, 0, d, 12, 0, 0, 0});
                record(days, L"速记", L"记录", "saved", at);
                record(days, L"对话", L"短句", "stay", at);
            }
            record(days, L"提醒", L"自动", "remind", jan-1);
            auto week = summarize(days, jan);
            check(!week.activeToday && week.streak == 7 && visit(days, week, jan) == "week",
                  "Memo seven active dates across New Year, deduplicated without passive reminders");
            check(summarize(days, minute({2027, 1, 0, 2, 10, 0, 0, 0})).streak == 0,
                  "Memo one missed day resets streak");
            record(days, L"便签快照", L"这一天", {}, jan);
            check(summarize(days, jan).streak == 8, "Memo first manual snapshot extends streak");
            Book quiet;
            quiet.tasks = {{L"定时", jan-1}};
            check(visit(quiet, summarize(quiet, jan-1), jan-1).empty() && quiet.morningDay.empty() &&
                  quiet.nextDue(jan-1) == 0 && visit(quiet, summarize(quiet, jan), jan) == "agenda",
                  "Memo 04:59 is quiet without muting alerts or consuming 05:00 briefing");
            Book empty;
            check(visit(empty, summarize(empty, jan), jan) == "openmorning" &&
                  visit(empty, summarize(empty, jan), jan+17*3600).empty(),
                  "Memo no timed tasks morning and quiet 22:00 boundary");
            Config faces;
            faces.portrait = 9;
            check(companionPortrait(faces, true, true, true) == 4 && companionPortrait(faces, false, true, true) == 3 &&
                  companionPortrait(faces, false, false, true) == 1 && companionPortrait(faces, false, false, false) == 9,
                  "Memo reminder, writing, finish and idle portrait priority");
            faces.frame = 2;
            bool frameKept = companionPortrait(faces, true, false, false) == 9;
            faces.frame = 0;
            faces.rotatePortrait = false;
            bool fixedKept = companionPortrait(faces, true, false, false) == 9;
            faces.rotatePortrait = true;
            faces.reactPortrait = false;
            save(faces);
            check(frameKept && fixedKept && !readConfig().reactPortrait && companionPortrait(faces, true, false, false) == 9,
                  "Memo state portraits respect fixed picture, frame and saved opt-out");
            fs::remove(home / L"settings.json");
            fs::remove(home / L"memo.json");
        }
        auto now = time(nullptr);
        auto date = localTime(now);
        check(minute(date) == now - now%60, "Memo local date and time");
        date.wMonth = 13;
        check(minute(date) == -1, "Memo rejects invalid date");
        Book sample;
        sample.note = L"第一行\r\nSecond line";
        sample.append(L"记录 📝");
        sample.x = -350;
        sample.y = 200;
        sample.top = true;
        sample.tasks = {{L"未来", now+3600}, {L"已完成", now-600, true}, {L"已读", now-500, false, true},
                        {L"无提醒"}, {L"到点", now}, {L"过期", now-60}};
        check(writeBook(sample), "Memo save");
        auto saved = readBook();
        check(saved.note == L"第一行\r\nSecond line\r\n记录 📝" && saved.top && saved.x == -350 &&
              saved.y == 200 && saved.tasks.size() == 6, "Memo multiline Unicode and position round trip");
        check(saved.nextDue(now) == 5, "Memo restart finds oldest overdue task");
        saved.tasks[5].acknowledged = true;
        check(saved.nextDue(now) == 4, "Memo handles simultaneous reminders");
        saved.tasks[4].done = true;
        check(saved.nextDue(now) == -1 && saved.nextDue(now+3600) == 0,
              "Memo skips completed, acknowledged and unscheduled tasks");
        fs::create_directory(home / L"memo.tmp");
        check(!writeBook(Book{}) && readBook().note == saved.note, "Memo failed save preserves previous data");
        fs::remove(home / L"memo.tmp");
        ofstream(home / L"memo.json") << "{";
        bool rejected = false;
        try { readBook(); } catch (...) { rejected = true; }
        check(rejected && fs::file_size(home / L"memo.json") == 1, "Memo malformed file preserved");
        fs::remove(home / L"memo.json");
        bool ready = start();
        check(ready, "Memo creates native controls");
        if (ready) {
            placeBar();
            check(IsWindowVisible(bar) && !IsWindowVisible(board) && !IsWindowVisible(editor) && !IsWindowVisible(alert),
                  "Memo unpinned startup leaves only the ball");
            auto clickBall = [] {
                expandBar(false);
                LPARAM pos = MAKELPARAM(30, 30);
                SendMessageW(bar, WM_LBUTTONDOWN, MK_LBUTTON, pos);
                SendMessageW(bar, WM_LBUTTONUP, 0, pos);
            };
            clickBall();
            clickBall();
            SendMessageW(bar, WM_TIMER, ballClickTimer, 0);
            check(IsWindowVisible(board) && !IsWindowVisible(editor), "Memo double click opens only the board");
            check(IsWindowVisible(item(Agenda)) && textOf(item(Agenda)).starts_with(L"今日 0") && book.journal.empty(),
                  "Memo intentional open shows empty agenda without logging a visit");
            const auto morning = minute({2026, 3, 0, 2, 9, 0, 0, 0});
            book.morningDay.clear();
            welcome(morning);
            bool greeted = showing(memo::Reply::Greeting);
            welcome(morning + 1);
            check(greeted && !showing(memo::Reply::Greeting) && readBook().morningDay == L"2026-03-02",
                  "Memo quick reopen does not replay the morning reply");
            syncBrief(time(nullptr));
            SendMessageW(board, WM_CLOSE, 0, 0);
            clickBall();
            check(spin([] { return IsWindowVisible(editor); }) && !IsWindowVisible(board),
                  "Memo single click opens only quick note");
            SendMessageW(editor, WM_CLOSE, 0, 0);
            SendMessageW(item(Note), EM_REPLACESEL, TRUE, LPARAM(L"原便签"));
            check(spin([] { return !dirty; }) && readBook().note == L"原便签", "Memo typing autosaves");
            check(readBook().journal.size() == 1 && book.journal.front().text == L"原便签",
                  "Memo direct editing records a snapshot");
            talk(1);
            check(book.journal.size() == 2 && readBook().journal.back().reply == response &&
                  !response.empty() && book.journal.back().text == L"有点累了。", "Memo dialogue recorded with the actual reply");
            showBoard(true);
            check(!IsWindowVisible(item(Agenda)) && brief.streak == 1, "Memo history hides agenda and typing starts streak");
            check(historyOpen && IsWindowVisible(item(Entries)) && !IsWindowVisible(item(Note)) &&
                  textOf(item(Body)).find(response) != W::npos, "Memo daily page shows the chosen conversation");
            SendMessageW(item(Timeline), BM_CLICK, 0, 0);
            check(!historyOpen && IsWindowVisible(item(Note)) && !IsWindowVisible(item(Entries)),
                  "Memo returns to current note");
            showBoard(true);
            todayKey = L"2026-01-01";
            loadDay(todayKey);
            SendMessageW(board, WM_TIMER, clockTimer, 0);
            check(journalDay == dayOf(time(nullptr)) && SendMessageW(item(Entries), LB_GETCOUNT, 0, 0) == 2,
                  "Memo midnight follows today without inventing events");
            setPage(false);
            SendMessageW(board, WM_CLOSE, 0, 0);
            SendMessageW(mainWin, WM_HOTKEY, 6, 0);
            check(IsWindowVisible(editor) && !taskMode && owns(item(Input)), "Memo Alt+N opens private quick note");
            SetWindowTextW(item(Input), L"会议记录");
            SendMessageW(item(Submit), BM_CLICK, 0, 0);
            check(readBook().note == L"原便签\r\n会议记录" && !IsWindowVisible(editor), "Memo quick append");
            quickNote();
            SetWindowTextW(item(Input), L"    code()\r\n");
            SendMessageW(board, WM_QUERYENDSESSION, 0, ENDSESSION_LOGOFF);
            {
                auto savedBook = readBook();
                auto recovered = savedBook.recovery;
                check(recovered && recovered->text == L"    code()\r\n" && !recovered->task &&
                      savedBook.note == L"原便签\r\n会议记录", "Memo logoff checkpoints draft without submitting");
                if (recovered) {
                    ShowWindow(editor, SW_HIDE);
                    compose(recovered->task, recovered->index, &*recovered);
                    SendMessageW(item(Pin), BM_CLICK, 0, 0);
                    memo::flush();
                    recovered = readBook().recovery;
                    check(recovered && recovered->text == L"    code()\r\n",
                          "Memo board autosave preserves recovered draft");
                    SendMessageW(item(Pin), BM_CLICK, 0, 0);
                }
            }
            SendMessageW(item(Submit), BM_CLICK, 0, 0);
            check(readBook().note.ends_with(L"\r\n    code()\r\n"), "Memo quick note preserves indentation and newline");
            check(!readBook().recovery, "Memo submitted recovery cannot duplicate on restart");
            SendMessageW(item(Add), BM_CLICK, 0, 0);
            SendMessageW(item(Alarm),BM_CLICK,0,0);
            compose(true);
            check(!alarmOn && chosenTime()==0, "Memo retains time-only draft on reopen");
            SendMessageW(item(Alarm),BM_CLICK,0,0);
            SendMessageW(item(Date), BM_CLICK, 0, 0);
            SendMessageW(item(schedule::HourLater), BM_CLICK, 0, 0);
            auto pickedDue = schedule::candidate();
            SendMessageW(item(schedule::Apply), BM_CLICK, 0, 0);
            SetWindowTextW(item(Input), L"复查");
            SendMessageW(item(Submit), BM_CLICK, 0, 0);
            check(book.tasks.size() == 1 && book.tasks.front().due > now, "Memo creates timed task");
            if (!book.tasks.empty()) {
                check(readBook().tasks[0].due == pickedDue, "Memo chosen time survives saving and reloading");
                check(readBook().tasks[0].createdDay == dayOf(time(nullptr)), "Memo creation date survives submission");
                check(pendingCount() == 1 && !IsWindowVisible(alert), "Memo pending badge before deadline");
                quickNote();
                auto focus = GetFocus();
                book.tasks.front().due = now-60;
                check(spin([] { return IsWindowVisible(alert) && ringing == 0; }), "Memo timer works with hidden board");
                auto entriesBefore = book.journal.size();
                check(book.journal.back().action == L"提醒" && readBook().tasks[0].announced &&
                      alertLine == book.journal.back().reply, "Memo first due event persists the displayed line");
                updateTasks(0);
                check(book.journal.size() == entriesBefore && ringing == 0,
                      "Memo active reminder refresh cannot log twice");
                check((GetWindowLongW(alert, GWL_EXSTYLE) & WS_EX_TOPMOST) && focus == item(Input) &&
                      GetFocus() == focus, "Memo topmost reminder leaves keyboard focus in quick note");
                RECT ball{}, popup{}, overlap{};
                GetWindowRect(bar, &ball);
                GetWindowRect(alert, &popup);
                check(!IntersectRect(&overlap, &ball, &popup), "Memo reminder avoids the floating ball");
                SetWindowTextW(item(Input), L"还在写");
                auto viewTimer = SetTimer(nullptr, 0, 30, answerMemoDialog);
                SendMessageW(item(ViewTask), BM_CLICK, 0, 0);
                KillTimer(nullptr, viewTimer);
                check(viewedWhileWriting && textOf(item(Input)) == L"还在写" && !taskMode,
                      "Memo reminder shows task without replacing active draft");
                SetWindowTextW(item(Input), L"");
                SendMessageW(editor, WM_CLOSE, 0, 0);
                SendMessageW(item(ViewTask), BM_CLICK, 0, 0);
                check(IsWindowVisible(editor) && editing == ringing && textOf(item(Input)) == L"复查",
                      "Memo reminder opens the matching task");
                SendMessageW(editor, WM_CLOSE, 0, 0);
                SendMessageW(item(Later), BM_CLICK, 0, 0);
                check(!IsWindowVisible(alert) && readBook().tasks.front().due >= now+600, "Memo snooze persists");
                check(book.journal.back().action == L"推迟" && !book.tasks[0].announced,
                      "Memo snooze permits one new reminder event");
                SendMessageW(item(Toggle), BM_CLICK, 0, 0);
                check(readBook().tasks.front().done && book.nextDue(now+7200) < 0 && pendingCount() == 0,
                      "Memo completion clears badge and stops alerts");
                check(showing(memo::Reply::Cleared) && brief.today.empty() && brief.yesterday.empty(), "Memo last completion clears agenda and enables brief smile");
                SendMessageW(item(Toggle), BM_CLICK, 0, 0);
                check(!showing(memo::Reply::Cleared), "Memo reopen cancels completion expression");
                SendMessageW(item(Edit), BM_CLICK, 0, 0);
                SendMessageW(item(Alarm),BM_CLICK,0,0);
                auto answer = SetTimer(nullptr, 0, 30, answerMemoDialog);
                SendMessageW(editor, WM_CLOSE, 0, 0);
                KillTimer(nullptr, answer);
                check(IsWindowVisible(editor), "Memo cancel discard protects reminder-only edit");
                if (!IsWindowVisible(editor)) {
                    compose(true, 0);
                    SendMessageW(item(Alarm),BM_CLICK,0,0);
                }
                SetWindowTextW(item(Input), L"不需要提醒");
                SendMessageW(item(Submit), BM_CLICK, 0, 0);
                check(!readBook().tasks.front().due && !book.tasks.front().done &&
                      book.tasks.front().title == L"不需要提醒", "Memo edit can clear an alarm");
                book.tasks.push_back({L"甲", now-120});
                book.tasks.push_back({L"乙", now-60});
                updateTasks(0);
                compose(true, 0);
                compose(true, 2);
                check(editing == 2 && textOf(item(Input)) == L"乙", "Memo switches clean editor to requested task");
                if (editing != 2) {
                    closeEditor();
                    compose(true, 2);
                }
                setTime(now+3600);
                SendMessageW(board, WM_QUERYENDSESSION, 0, ENDSESSION_LOGOFF);
                SendMessageW(item(Ack), BM_CLICK, 0, 0);
                check(selection() == 0, "Memo independent reminder keeps board selection");
                auto pendingEdit = readBook().recovery;
                check(pendingEdit && pendingEdit->index == 2 && pendingEdit->due > now,
                      "Memo reminder action preserves checkpointed task edit");
                check(ringing == 2 && book.tasks[1].acknowledged && !book.tasks[1].done,
                      "Memo acknowledging advances queue without completing");
                SendMessageW(item(Finish), BM_CLICK, 0, 0);
                SendMessageW(item(Submit), BM_CLICK, 0, 0);
                check(readBook().tasks.at(2).done, "Memo stale edit cannot reopen a just-completed reminder");
                check(!IsWindowVisible(alert) && readBook().nextDue(now+3600) == -1,
                      "Memo finishing last reminder clears queue across restart");
                ShowWindow(board, SW_SHOW);
                SendMessageW(item(List), LB_SETCURSEL, 0, 0);
                compose(true);
                SetWindowTextW(item(Input), L"新任务");
                answer = SetTimer(nullptr, 0, 30, answerMemoDialog);
                auto priorTask = book.tasks[1].id;
                auto removedTask = book.tasks[0].id;
                SendMessageW(item(Remove), BM_CLICK, 0, 0);
                KillTimer(nullptr, answer);
                locateTask(priorTask);
                locateTask(removedTask);
                check(selection() >= 0 && book.tasks[selection()].id == priorTask,
                      "Memo agenda locates by stable identity, ignores a deleted item");
                auto after = readBook();
                check(after.journal.back().action == L"删除" && after.journal.back().text == L"不需要提醒" &&
                      any_of(after.journal.begin(), after.journal.end(), [](auto &e) { return e.action == L"完成"; }),
                      "Memo deletion keeps previous activity and records correct task");
                check(!after.tasks.empty() && after.tasks.front().title == L"新任务" &&
                      none_of(after.tasks.begin(), after.tasks.end(), [](auto &t){ return t.title == L"不需要提醒"; }),
                      "Memo delete targets original task after concurrent insert");
                ShowWindow(board, SW_HIDE);
            }
            KillTimer(board, clockTimer);
            checkRoutines(check);
            ShowWindow(bar, SW_HIDE);
            book = {};
            brief = {};
            fs::remove(home / L"memo.json");
        }
    }
    fs::remove(home);
    check(language(L"Transformer encoder") == Foreign, "English");
    check(language(L"本研究采用 Transformer encoder") == Chinese, "mixed");
    check(language(L"蛋白质序列特征") == Chinese, "Chinese");
    check(language(L"123.45") == Skip && language(L"#&*") == Skip, "numbers");
    check(language(L"Ki") == Foreign && language(L"ATP") == Foreign, "terms");
    check(sentence(L"Foo. Gene ", L"expression", L" increased. More") == L"Gene expression increased.",
          "context");
    check(sentence(W(200, L'x'), L"a", L"") == L"", "ambiguous");
    check(unprotect(protect(L"dummy-key")) == L"dummy-key", "DPAPI roundtrip");
    HDC dc = GetDC(nullptr);
    auto bitmap = CreateCompatibleBitmap(dc, 72, 40);
    ReleaseDC(nullptr, dc);
    auto img = png(bitmap);
    DeleteObject(bitmap);
    check(img.starts_with("iVBOR"), "WIC png");
    check((GetWindowLongW(card, GWL_EXSTYLE) & WS_EX_NOACTIVATE) != 0, "no activate");

    SetWindowPos(card, nullptr, -30000, -30000, cardWidth, cardHeight, SWP_NOACTIVATE | SWP_NOZORDER);
    output = W(500, L'译');
    paintCard(card);
    check(target && maxY > 0, "native long translation");
    SendMessageW(card, WM_MOUSEWHEEL, MAKEWPARAM(0, -120), 0);
    check(scrollY > 0 && scrollY <= maxY, "scroll");
    target.Reset();

    scrollY = 0;
    output = L"测试";
    paintCard(card);
    check(target && maxY == 0, "opaque rendering");
    target.Reset();

    {
        equations::Document doc;
        auto layout = [&](const W &s, float width = 400.f, bool pending = false) {
            doc.layout(s, width, pending);
            return doc.rendered > 0 && doc.failed == 0 && doc.height > 0;
        };
        check(layout(LR"(令 \(x_i\) 表示观测值，$n$ 为总数。\[\bar{x}=\frac{1}{n}\sum_{i=1}^n x_i\])") &&
                  doc.parts.size() == 2 && doc.rendered == 3 &&
                  doc.parts[0].pieces[1].x > doc.parts[0].pieces[0].x,
              "inline math and display layout");
        check(layout(LR"($$\sqrt{\frac{1}{n-1}\sum_{i=1}^{n}(x_i-\bar{x})^2}$$)") && doc.height > 70,
              "nested radical sum and fraction");
        check(
            layout(
                LR"(\[\begin{aligned}\int_0^a x^2\,dx &= \left[\frac{x^3}{3}\right]_0^a \\ &= \frac{a^3}{3}-0\end{aligned}\])") &&
                doc.height > 95,
            "aligned derivation and stretchy brackets");
        check(
            layout(
                LR"(\[f(x)=\begin{cases}x & x\ge0\\-x & x<0\end{cases}\quad A=\begin{bmatrix}\alpha&\beta\\1&0\end{bmatrix}\])"),
            "cases and matrices");
        check(layout(LR"(\[\mathcal{L}(\boldsymbol{\theta})=\mathbb{E}_{x\sim p}[\log p_\theta(x)]\])"),
              "model notation and Greek letters");
        check(layout(LR"(\[\lim_{x\to0}\frac{\sin x}{x}=1,\quad\sqrt[3]{8}=2\])"), "limit and indexed root");
        check(!layout(LR"(成本 $20 和 $30)") && doc.failed == 0 && !doc.parts.empty(), "currency stays text");
        check(!layout(LR"(前文\[\unknown{x}\]后文 \(y^2\))") && doc.rendered == 1 && doc.failed == 1 &&
                  doc.parts[0].paragraph,
              "unsupported command keeps source and next formula");
        check(!layout(LR"(\[\frac{1}{2\])") && doc.failed == 1, "malformed braces");
        check(!layout(L"\\[" + W(80, L'{') + L"x" + W(80, L'}') + L"\\]") && doc.failed == 1,
              "math recursion bound");
        check(!layout(L"\\[" + W(2100, L'x') + L"\\]") && doc.failed == 1, "equation length limit");
        check(!layout(LR"(推导 \[\frac{1})", 400, true) && doc.failed == 0 && doc.height > 0,
              "unfinished stream placeholder");
        check(layout(LR"(推导 \[\frac{1}{2}\])"), "complete streamed fraction");
        W longEq = LR"(\[y=a_1+b_2+c_3+d_4+e_5+f_6+g_7+h_8+i_9+j_{10}\])";
        check(layout(longEq, 240) && doc.parts.front().overflow > 0, "long equation stays readable");
        auto &part = doc.parts.front();
        float arrow = part.y + part.h + 12;
        check(doc.pan(230, arrow, 0, true) && part.offset > 0 && doc.pan(10, arrow, 0, true) &&
                  part.offset == 0,
              "pan long equation both ways");
        check(layout(longEq, 750) && doc.parts.front().overflow == 0, "wide resize resets panning");
        output = longEq;
        paintCard(card);
        auto pos = MAKELPARAM(cardWidth - int(149 * scale), int(25 * scale));
        check(target && mathDoc.rendered == 1 && !rawMath, "native math paint");
        SendMessageW(card, WM_LBUTTONDOWN, 0, pos);
        check(rawMath && output == longEq, "view exact source");
        SendMessageW(card, WM_LBUTTONDOWN, 0, MAKELPARAM(cardWidth - int(149 * scale), int(25 * scale)));
        check(!rawMath && output == longEq, "restore formula without network");
        closeCard();
        check(mathDoc.source.empty() && mathDoc.parts.empty(), "release math cache on close");
    }
    active.id = ++serial;
    output = L"current";
    SendMessageW(mainWin, RESULT, 0, (LPARAM) new Reply{0, L"stale"});
    check(output == L"current", "late reply");
    pinned = true;
    dismiss();
    check(active.id != 0, "pinned remains");
    pinned = false;
    dismiss();
    check(!active.id, "transient dismissed");
    selecting = true;
    auto oldEpoch = ++selectionEpoch;
    SendMessageW(mainWin, WM_TIMER, 11, 0);
    check(!selecting && selectionEpoch != oldEpoch && state == State::Failed, "selection timeout recovery");
    selecting = true;
    SendMessageW(mainWin, SELECTED, oldEpoch, (LPARAM) new Job{});
    check(selecting, "old selection cannot reset current reader");
    dismiss();
    {
        Job probe;
        probe.issue = CaptureIssue::NoText;
        check(quietSelection(probe), "automatic empty selection stays quiet");
        probe.manual = true;
        check(!quietSelection(probe), "manual empty selection shows guidance");
        probe.manual = false;
        probe.issue = CaptureIssue::Changed;
        check(!quietSelection(probe), "clipboard restore problems stay visible");
        auto idle = hud::sample(State::Ready, Fault::None, 0, true);
        auto frame = [](Fault f, unsigned ms, bool moving = true) {
            return hud::sample(State::Failed, f, ms, moving);
        };
        check(hud::sample(State::Reading, Fault::None, 135, true).strength == 0 &&
                  hud::sample(State::Skipped, Fault::None, 300, true).strength == 0,
              "no flash for fast skips");
        check(frame(Fault::Access, 0).light == idle.light && frame(Fault::Access, 160).light != idle.light &&
                  frame(Fault::Access, 5200).strength == 0,
              "alarm enters and returns to blue");
        check(frame(Fault::Access, 500).cuts == 6 && frame(Fault::Network, 500).cuts == 2 &&
                  frame(Fault::Limited, 500).cuts == 3 && frame(Fault::Service, 500).cuts == 4,
              "distinct alarm sectors");
        check(frame(Fault::Network, 160).strength > 0 && frame(Fault::Network, 160).strength < 1 &&
                  frame(Fault::Network, 320).strength == 1,
              "rail entry blends for 320 ms");
        check(frame(Fault::Network, 390).marks[0] != frame(Fault::Network, 770).marks[0] &&
                  frame(Fault::Network, 390).marks[1] == frame(Fault::Network, 770).marks[1],
              "rail pulses only active marks");
        check(frame(Fault::Limited, 90, false).width == frame(Fault::Limited, 1000, false).width &&
                  frame(Fault::Limited, 90, false).light == frame(Fault::Limited, 1000, false).light,
              "static warning under reduced motion");
        check(hud::sample(State::Sending, Fault::None, 210, true).width <
                  hud::sample(State::Sending, Fault::None, 850, true).width,
              "blue pulse");
        reportState(State::Failed, L"test", {}, Fault::Network);
        hud::started -= 5201;
        SendMessageW(bar, WM_TIMER, hud::timer, 0);
        check(state == State::Ready && fault == Fault::None && detail.empty(), "alarm expiry clears error");
        reportState(State::Sending, L"test");
        SendMessageW(bar, WM_TIMER, hud::timer, 0);
        check(state == State::Sending, "old animation tick cannot cancel new request");
        closeCard();
        check(state == State::Ready, "cancel clears busy halo");
    }
    check(auxiliary(RegisterClipboardFormatW(L"text/x-moz-url-priv")), "Firefox PDF text metadata");
    active = {};
    active.text = L"term";
    output = L"术语";
    auto small = desiredSize(1400, 960);
    active.deep = true;
    output = W(880, L'读');
    auto big = desiredSize(1400, 960);
    check(big.cx > small.cx && big.cy > small.cy && big.cy <= 653,
          "responsive card dimensions and height limit");
    check(wholeImage(L"README.md").empty(), "reject unsupported image data");
    {
        auto folder = fs::temp_directory_path() / (L"REIsaidSlides-" + to_wstring(GetCurrentProcessId()));
        fs::create_directories(folder);
        ofstream(folder / L"0.png") << "invalid";
        fs::copy_file(L"assets/rei-smile.png", folder / L"1.png", fs::copy_options::overwrite_existing);
        fs::copy_file(L"frames.png", folder / L"2.PNG", fs::copy_options::overwrite_existing);
        album::Slide a, b, back;
        album::nextSlide(folder.wstring(), L"", a);
        album::nextSlide(folder.wstring(), a.file, b);
        album::nextSlide(folder.wstring(), b.file, back);
        check(!a.pixels.empty() && a.file.ends_with(L"1.png") && b.width == 768 && b.height < b.width &&
              back.file == a.file, "album skips invalid files, scales and wraps");
        fs::remove_all(folder);
    }
    active = {};
    output.clear();
    if (args.size() > 7) {
        Config c;
        c.url = L"http://127.0.0.1:" + args.substr(7) + L"/v1";
        c.model = L"text-test";
        c.vision = L"vision-test";
        c.key = L"test-key";
        vector<W> ids;
        auto status = checkModels(c, ids);
        check(ids == vector<W>{L"text-test", L"vision-test"} && status.find(L"2") != W::npos,
              "GET models filters, sorts and deduplicates IDs");
        Job j;
        j.id = serial;
        j.text = L"expression";
        Config reasoning = c;
        reasoning.model = L"effort-test";
        check(translate(j, reasoning) == L"default", "omit default reasoning effort");
        reasoning.effort = 3;
        reasoning.deepEffort = 5;
        check(translate(j, reasoning) == L"low", "translation effort");
        j.deep = true;
        check(translate(j, reasoning) == L"high", "explanation effort");
        j.deep = false;
        j.example = true;
        check(translate(j, reasoning) == L"high", "example effort");
        j.example = false;
        reasoning.model = L"unsupported";
        check(translate(j, reasoning).find(L"模型默认") != W::npos, "unsupported effort message");
        j.context = L"Gene expression increased.";
        check(translate(j, c) == L"表达", "text api");
        j.context.clear();
        check(translate(j, c) == L"选区", "context disabled");
        j.image = wide(img);
        check(translate(j, c) == L"图像", "vision api");
        j.image.clear();
        check((GetWindowLongW(bar, GWL_EXSTYLE) & WS_EX_NOACTIVATE) != 0, "toolbar no activation");
        check(auxiliary(RegisterClipboardFormatW(L"Chromium internal source RFH token")) &&
                  !auxiliary(CF_HDROP),
              "browser clipboard metadata");
        cfg = c;
        auto clickBar = [](int x, int y) {
            int d = GetDpiForWindow(bar);
            LPARAM point = MAKELPARAM(MulDiv((leftWing ? 0 : ballSize()) + x, d, 96),
                                      MulDiv(wingTop() + y, d, 96));
            SendMessageW(bar, WM_LBUTTONDOWN, MK_LBUTTON, point);
            SendMessageW(bar, WM_LBUTTONUP, 0, point);
        };
        for (int i = 1; i < int(size(frameSizes)); ++i) {
            cfg.frame = i;
            placeBar();
            expandBar(true);
            int left = leftWing ? 0 : ballSize();
            check(barAction(left+44, wingTop()+36) == QuickEntry && barAction(left+180, wingTop()+36) == NewTask &&
                  barAction(left+303, wingTop()+36) == ShowBoard, "Memo first row on frame " + to_string(ballSize()));
            clickBar(311, 14);
            check(barAction(left + 44, wingTop()+36) == 2 && barAction(left + 330, wingTop()+36) == 6 &&
                  barAction(leftWing ? wing+10 : 10, 12) == 1 && barAction(left+44, 2) == 0,
                  "album hit targets " + to_string(ballSize()));
            expandBar(false);
        }
        cfg.frame = 0;
        placeBar();
        check(!expanded && barAction(30, 30) == 1, "floating ball");
        expandBar(true);
        int origin = leftWing ? 0 : ballSize();
        clickBar(180, 36);
        check(!expanded && IsWindowVisible(memo::editor) && memo::taskMode, "Memo toolbar starts a new task");
        SendMessageW(memo::editor, WM_CLOSE, 0, 0);
        expandBar(true);
        clickBar(311, 14);
        check(barAction(origin + 44, wingTop()+36) == 2 && barAction(origin + 190, wingTop()+36) == 4 &&
                  barAction(origin + 260, wingTop()+36) == 5 && barAction(origin + 330, wingTop()+36) == 6,
              "ball actions");
        check(imageFormat(CF_DIB) && imageFormat(RegisterClipboardFormatW(L"WeChatScreenshotFormat")) &&
                  !imageFormat(CF_HDROP),
              "screenshot formats");
        expandBar(false);
        auto pressShot = [&]() {
            expandBar(true);
            clickBar(311, 14);
            clickBar(190, 36);
        };
        pressShot();
        check(IsWindowVisible(overlay) && !IsWindowVisible(bar), "toolbar opens screenshot");
        SendMessageW(overlay, WM_KEYDOWN, VK_ESCAPE, 0);
        check(!IsWindowVisible(overlay) && IsWindowVisible(bar), "screenshot cancel");
        // Use synthetic pixels only, including when a local test server is supplied.
        captureRegion = [](RECT r) -> HBITMAP {
            if (r.right - r.left != 96 || r.bottom - r.top != 40)
                return nullptr;
            auto screen = GetDC(nullptr);
            auto b = CreateCompatibleBitmap(screen, 96, 40);
            auto mem = CreateCompatibleDC(screen);
            auto old = SelectObject(mem, b);
            PatBlt(mem, 0, 0, 96, 40, WHITENESS);
            SelectObject(mem, old);
            DeleteDC(mem);
            ReleaseDC(nullptr, screen);
            return b;
        };
        pressShot();
        SendMessageW(overlay, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(90, 90));
        SendMessageW(overlay, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(186, 130));
        SendMessageW(overlay, WM_LBUTTONUP, 0, MAKELPARAM(186, 130));
        check(state == State::Sending, "screenshot triggers blue ring");
        captureRegion = grab;
        for (int i = 0; i < 200; i++) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (output == L"图像" && !running)
                break;
            Sleep(10);
        }
        check(output == L"图像" && IsWindowVisible(card) && !IsWindowVisible(overlay) && IsWindowVisible(bar),
              "drag screenshot to translated card");
        closeCard();
        auto toggle = []() {
            auto click = MAKELPARAM(cardWidth - int(70 * scale), cardHeight - int(25 * scale));
            SendMessageW(card, WM_LBUTTONDOWN, MK_LBUTTON, click);
            SendMessageW(card, WM_LBUTTONUP, 0, click);
        };
        auto exampleClick = []() {
            auto p = MAKELPARAM(cardWidth - int(148 * scale), cardHeight - int(25 * scale));
            SendMessageW(card, WM_LBUTTONDOWN, MK_LBUTTON, p);
            SendMessageW(card, WM_LBUTTONUP, 0, p);
        };
        reportState(State::Done);
        check(spin([] { return state == State::Ready; }), "native timer restores idle after success");
        bool launched = startPicture(L"card.png", true, {130, 130});
        check(state == State::Sending, "whole image triggers blue ring");
        check(launched && spin([] {
                  return active.whole && active.deep && !running && savedViews[1] == L"图像解读";
              }),
              "file to direct interpretation");
        toggle();
        check(spin([] { return active.whole && !active.deep && !running && savedViews[0] == L"图像"; }),
              "file to translation");
        exampleClick();
        check(spin([] { return output == L"读图例子" && active.example && !running; }),
              "image example request");
        toggle();
        check(!active.deep && !active.example && output == L"图像", "example back to translation");
        auto imageNote = snapshotNote();
        check(imageNote.original.empty() && imageNote.multiple() &&
                  notes::render(imageNote, {true, true}).find(L"## 原文") == W::npos,
              "image notes omit source pixels");
        cfg.model = L"limited";
        toggle();
        check(active.deep && output == L"图像解读" && !running, "cached image analysis without network");
        toggle();
        check(!active.deep && output == L"图像" && !running, "cached translation without network");
        int w0 = cardWidth, h0 = cardHeight;
        auto grip = MAKELPARAM(cardWidth - int(10 * scale), cardHeight - int(10 * scale));
        SendMessageW(card, WM_LBUTTONDOWN, MK_LBUTTON, grip);
        SendMessageW(card, WM_LBUTTONUP, 0, grip);
        output = W(1800, L'译');
        fitCard();
        check(customSize && pinned && w0 == cardWidth && h0 == cardHeight, "resize grip locks dimensions");
        SendMessageW(card, WM_RBUTTONUP, 0, grip);
        check(!customSize && cardHeight > h0, "auto size reset");
        closeCard();
        check(savedViews[0].empty() && savedViews[1].empty() && active.image.empty(),
              "discard views on close");
        cfg = c;
        Job sample;
        sample.text = L"expression";
        sample.id = ++serial;
        sample.deep = true;
        sample.manual = true;
        request(sample);
        check(spin([] { return output == L"英文解读" && !running; }),
              "manual interpretation without allowlist");
        check(speaker() == L"绫波丽解释道" && output == L"英文解读", "separate speaker and answer");
        cfg.motion = false;
        exampleClick();
        check(state == State::Sending && !hud::motion, "followup uses reduced motion");
        check(phase == Phase::Waiting && !animate && canGoBack(), "reduced motion during request");
        toggle();
        check(active.deep && phase == Phase::Answer && output == L"英文解读",
              "cancel follow-up restores answer");
        check(spin([] { return !running; }) && output == L"英文解读", "stale follow-up ignored");
        cfg.model = L"limited";
        exampleClick();
        check(spin([] { return phase == Phase::Notice && !running; }) && canGoBack(),
              "error retains preceding answer");
        check(state == State::Failed && fault == Fault::Limited && detail.find(L"受限") != W::npos,
              "rate limit reaches HUD");
        toggle();
        check(output == L"英文解读" && state == State::Ready, "back after failed follow-up");
        cfg = c;
        exampleClick();
        check(spin([] { return output == L"具体例子" && !running; }) && active.view() == 2,
              "text example reply");
        exampleClick();
        check(active.deep && output == L"英文解读" && !running, "back to cached explanation");
        check(canExport() && footerAction(18, 175, 306, 200) == 8 && footerAction(217, 175, 536, 200) == 8 &&
                  footerAction(320, 175, 536, 200) == 3,
              "export and copy hit areas at minimum and regular width");
        pendingReply = true;
        check(!canExport() && footerAction(217, 175, 536, 200) == 0, "no incomplete streaming export");
        pendingReply = false;
        auto note = snapshotNote();
        check(note.original == L"expression" && note.current == 1 && note.replies[2] == L"具体例子" &&
                  !running,
              "export snapshot reuses cached answers");
        exampleClick();
        check(output == L"具体例子" && !running, "reopen cached example");
        closeCard();
        check(!animate && savedViews[2].empty() && !canGoBack(), "no motion or example after close");
        ShowWindow(bar, SW_HIDE);
        cfg = c;
        cfg.model = L"math-stream";
        Job mathJob;
        mathJob.text = L"Sample variance";
        mathJob.deep = true;
        mathJob.id = ++serial;
        mathJob.pt = {250, 250};
        request(mathJob);
        check(spin([] { return !running && !pendingReply && !savedViews[1].empty(); }) &&
                  mathDoc.rendered == 2 && mathDoc.failed == 0 && mathDoc.source == output,
              "SSE to math explanation card");
        closeCard();
        mathJob.id = ++serial;
        mathJob.image = wide(img);
        mathJob.text.clear();
        cfg.vision = L"math-stream";
        request(mathJob);
        check(spin([] { return !running && !pendingReply && !savedViews[1].empty(); }) &&
                  mathDoc.rendered == 2 && mathDoc.failed == 0,
              "vision math prompt and layout");
        closeCard();
        cfg = {};
        j.id = serial;
        c.model = L"streaming";
        check(translate(j, c) == L"变构调节", "SSE chunks");
        c.model = L"fallback";
        check(translate(j, c) == L"选区", "non-stream fallback");
        c.model = L"limited";
        check(translate(j, c).find(L"受限") != W::npos, "429");
        Fault tag;
        auto issue = [&](W model, Fault expected) {
            c.model = model;
            bool ok;
            auto value = translate(j, c, true, &ok, &tag);
            return !value.empty() && !ok && tag == expected;
        };
        check(issue(L"denied", Fault::Access), "403 access alarm");
        check(issue(L"offline", Fault::Network), "broken connection alarm");
        check(issue(L"gateway", Fault::Service), "502 service alarm");
        c.model = L"text-test";
        check(translate(j, c, true, nullptr, &tag) == L"选区" && tag == Fault::None,
              "success clears alarm type");
    }
    return bad;
}
