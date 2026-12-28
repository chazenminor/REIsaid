#pragma once
namespace memo {
// Run only inside checks()'s disposable home, after the baseline window tests stop the clock.
template <typename Check> void checkRoutines(Check check) {
    auto at = [](int y, int m, int d, int h = 9, int min = 0) {
        return minute({WORD(y), WORD(m), 0, WORD(d), WORD(h), WORD(min), 0, 0});
    };
    auto midnight = at(2027, 12, 31, 23, 55);
    check(schedule::shortcut(schedule::Ten, midnight) == at(2028, 1, 1, 0, 5) &&
              schedule::shortcut(schedule::Half, midnight) == at(2028, 1, 1, 0, 25) &&
              schedule::shortcut(schedule::Tomorrow, midnight) == at(2028, 1, 1, 9),
          "Memo shortcuts cross midnight and year boundaries");
    check(schedule::shortcut(schedule::Tomorrow, at(2028, 2, 28)) == at(2028, 2, 29) &&
              schedule::dateLabel(at(2028, 3, 1), at(2028, 2, 28)).starts_with(L"后天"),
          "Memo leap day shortcuts and relative labels");
    auto friday = at(2026, 12, 25);
    Task t{L"记录进度", friday};
    t.repeat = -1;
    check(nextOccurrence(t, friday) == at(2026, 12, 28), "Memo weekday repeat skips weekends");
    t.repeat = 7;
    check(nextOccurrence(t, at(2027, 1, 8, 12)) == at(2027, 1, 15),
          "Memo overdue weekly task advances across year without a backlog");
    t.repeat = 3;
    check(nextOccurrence(t, friday - 60) == at(2026, 12, 28) &&
              nextOccurrence(t, at(2026, 12, 31, 8)) == at(2026, 12, 31),
          "Memo early and late completion use calendar interval");
    t.repeat = 1;
    t.scheduled = at(2028, 2, 28, 23, 55);
    t.due = t.scheduled + 600;
    check(nextOccurrence(t, t.due) == at(2028, 2, 29, 23, 55),
          "Memo snooze across midnight keeps scheduled time on leap day");
    check(parseRepeat(L"0") == -2 && parseRepeat(L"366") == -2 && parseRepeat(L"每 14 天") == 14 &&
              parseRepeat(L"30") == 30 && parseRepeat(L"工作日") == -1 && parseRepeat(L"每周") == 7,
          "Memo recurrence choices and custom range validation");
    Book sample;
    sample.tasks = {t};
    sample.tasks[0].announced = true;
    check(advanceOccurrence(sample, 0, true, t.due) && !sample.tasks[0].announced && !sample.tasks[0].done &&
              sample.journal.back().action == L"跳过" && sample.tasks.size() == 1,
          "Memo skip renews one task and does not log completion");
    auto prev = sample.tasks[0].due;
    check(advanceOccurrence(sample, 0, false, prev) && sample.tasks[0].due == at(2028, 3, 1, 23, 55) &&
              sample.journal.back().action == L"完成",
          "Memo recurrence completion keeps history and renews once");
    sample.focusUntil = friday + 1500;
    sample.bubbles = false;
    sample.autoBackup = false;
    sample.eveningReview = false;
    check(!sample.checkUpdates, "Memo update check is opt-in");
    sample.checkUpdates = true;
    check(writeBook(sample) && readBook().checkUpdates, "Memo update opt-in survives restart");
    check(writeBook(sample), "Memo save repeat and running focus timer");
    auto restored = readBook();
    check(restored.tasks.at(0).repeat == 1 && restored.tasks[0].scheduled == sample.tasks[0].scheduled &&
              restored.focusUntil == sample.focusUntil && !restored.eveningReview && !restored.bubbles &&
              !restored.autoBackup,
          "Memo restart preserves routines and opt-outs");
    auto last = restored.lastActive;
    check(!finishFocus(restored, friday + 1499) && finishFocus(restored, friday + 1500) &&
              !finishFocus(restored, friday + 1501) && restored.focusReady && !restored.focusUntil &&
              restored.lastActive == last && writeBook(restored) && readBook().focusReady,
          "Memo focus fires exactly once, persists acknowledgement state and is not a user visit");
    check(!summarize(restored, friday + 1500).streak,
          "Memo automatic timer expiry does not manufacture streaks");
    record(restored, L"速记", L"Test ABC\r\n第二行", "saved", friday + 1700);
    auto &entry = restored.journal.back();
    check(matchesEntry(entry, L"2026-12", L"abc") && matchesEntry(entry, L"", L"第二行") &&
              matchesEntry(entry, L"", entry.reply) && !matchesEntry(entry, L"2026-11", L"abc"),
          "Memo keyword, reply, month and multiline archive filtering");
    restored.tasks.push_back({L"未定时"});
    auto review = reviewOf(restored, dayOf(friday));
    check(review.finished == 0 && review.sessions == 1 && review.open == 1 && review.notes == 1 &&
              review.text.find(L"第二行") != W::npos,
          "Memo nightly review excludes future tasks and preserves note text");
    auto evening = at(2026, 12, 25, 21, 30);
    check(!reviewDue(restored, evening) && !reviewDue(sample, evening),
          "Memo evening recap respects opt-out");
    restored.bubbles = restored.eveningReview = true;
    check(!reviewDue(restored, evening - 1) && reviewDue(restored, evening) &&
              !reviewDue(restored, evening + 1800),
          "Memo automatic recap limited to 21:30 through 21:59");
    restored.reviewDay = dayOf(evening);
    check(!reviewDue(restored, evening + 60), "Memo evening recap once per day");
    check(writeBook(restored) && backupBook(restored, friday, true), "Memo atomic backup and month archives");
    auto slot = backupDir() / L"memo-5.json";
    auto read = [](fs::path p) {
        ifstream f(p, ios::binary);
        return string(istreambuf_iterator<char>(f), {});
    };
    auto md = read(backupDir() / L"months" / L"2026-12.md");
    check(read(slot) == read(home / L"memo.json") && md.find("2026-12-25") != string::npos &&
              md.find("Test ABC") != string::npos && md.find("2028-") == string::npos &&
              fs::exists(backupDir() / L"months" / L"2028-02.md"),
          "Memo weekday snapshot matches source and monthly Markdown separates dates");
    auto previous = read(slot);
    fs::create_directory(backupDir() / L"snapshot.tmp");
    check(!backupBook(restored, friday, true) && read(slot) == previous &&
              read(home / L"memo.json") == previous,
          "Memo failed backup leaves prior snapshot and primary untouched");
    fs::remove_all(backupDir());
    auto link = home / L"test.lnk";
    ComPtr<IShellLinkW> object;
    ComPtr<IPersistFile> file;
    wchar_t args[64]{};
    check(createShortcut(link) &&
              SUCCEEDED(
                  CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&object))) &&
              SUCCEEDED(object.As(&file)) && SUCCEEDED(file->Load(link.c_str(), STGM_READ)) &&
              SUCCEEDED(object->GetArguments(args, 64)) && W(args) == L"--startup",
          "Memo shortcut round trip in isolated test folder only");
    fs::remove(link);
    book = {};
    book.autoBackup = false;
    ringing = editing = -1;
    ShowWindow(editor, SW_HIDE);
    ShowWindow(alert, SW_HIDE);
    ShowWindow(bubble, SW_HIDE);
    placeBar();
    updateTasks(-1);
    compose(true);
    auto click = [](int id) { SendMessageW(item(id), BM_CLICK, 0, 0); };
    auto press = [](WPARAM k) {
        MSG msg{};
        msg.hwnd = GetFocus();
        msg.message = WM_KEYDOWN;
        msg.wParam = k;
        return memo::key(msg);
    };
    auto original = chosenTime();
    click(Date);
    check(schedule::open && IsWindowVisible(item(schedule::Hour)) && !IsWindowVisible(item(Input)) &&
              !IsWindowVisible(item(Submit)), "Memo picker stays in the editor and hides task controls");
    click(schedule::Tomorrow);
    auto tomorrow = schedule::shortcut(schedule::Tomorrow, time(nullptr));
    check(schedule::candidate() == tomorrow && chosenTime() == original && !hasDraft(),
          "Memo picker previews without mutating the draft");
    check(press(VK_ESCAPE) && !schedule::open && chosenTime() == original && GetFocus() == item(Date) &&
              IsWindowVisible(item(Input)), "Memo Esc cancels just the picker and restores focus");
    check(press(VK_F4) && schedule::open, "Memo opens the time picker with F4");
    click(schedule::Tomorrow);
    auto selected = schedule::selected;
    auto start = schedule::first;
    click(schedule::Next);
    check(schedule::first > start && schedule::selected == selected && schedule::candidate() == tomorrow,
          "Memo browsing months preserves chosen time");
    click(schedule::Previous);
    check(schedule::first == start, "Memo month navigation returns to the same calendar");
    auto index = int((selected - schedule::cell(0)).count());
    click(schedule::FirstDay + index);
    check(press(VK_RIGHT) && schedule::selected == selected + std::chrono::days(1) &&
              press(VK_LEFT) && schedule::selected == selected, "Memo arrow keys move the selected day");
    check(press('1') && GetFocus() == item(schedule::Hour), "Memo typing on calendar starts hour entry");
    for (auto digit : W(L"837"))
        SendMessageW(GetFocus(), WM_CHAR, digit, 0);
    check(schedule::candidate() == schedule::at(selected, 18, 37) && GetFocus() == item(schedule::Minute),
          "Memo four-digit keyboard entry advances to minutes");
    click(schedule::LastQuarter);
    click(schedule::MinuteUp);
    SendMessageW(item(schedule::Hour), WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), 0);
    check(schedule::candidate() == schedule::at(selected, 17, 46),
          "Memo quarter hours, step buttons and mouse wheel");
    SetWindowTextW(item(schedule::Minute), L"60");
    check(!IsWindowEnabled(item(schedule::Apply)) && press(VK_RETURN) && schedule::open &&
              chosenTime() == original, "Memo invalid minutes cannot be accepted by Enter");
    SetWindowTextW(item(schedule::Minute), L"05");
    SetWindowTextW(item(schedule::Hour), L"24");
    check(!IsWindowEnabled(item(schedule::Apply)), "Memo rejects hour 24");
    schedule::fill(time(nullptr) - 3600);
    check(!IsWindowEnabled(item(schedule::Apply)), "Memo picker blocks elapsed times");
    click(schedule::Tomorrow);
    auto alternative = schedule::candidate();
    setTime(original + 60);
    check(schedule::candidate() == alternative, "Memo pending time edit survives a concurrent reschedule");
    click(schedule::Cancel);
    check(chosenTime() == original + 60, "Memo cancelling reveals the current reminder after rescheduling");
    setTime(original);
    SetWindowTextW(item(Repeat), L"工作日");
    click(Date);
    auto saturday = selected + std::chrono::days((13 - std::chrono::weekday(selected).iso_encoding()) % 7);
    schedule::choose(saturday);
    check(!IsWindowEnabled(item(schedule::Apply)), "Memo weekday picker rejects Saturday");
    schedule::choose(saturday + std::chrono::days(2));
    check(IsWindowEnabled(item(schedule::Apply)), "Memo weekday picker accepts Monday");
    click(schedule::Cancel);
    SetWindowTextW(item(Repeat), L"3");
    check(hasDraft() && checkpoint() && readBook().recovery->repeatText == L"3",
          "Memo logoff protects repeat-only drafts");
    SetWindowTextW(item(Input), L"定时复习 ABC");
    submit();
    check(book.tasks.size() == 1 && book.tasks[0].repeat == 3 && !readBook().recovery,
          "Memo native editor commits a three-day task");
    if (!book.tasks.empty()) {
        book.tasks[0].due = book.tasks[0].scheduled = time(nullptr) - 60;
        updateTasks(0);
        compose(true, 0);
        SetWindowTextW(item(Input), L"修改后 ABC");
        auto scheduled = book.tasks[0].scheduled;
        changeTask(Later);
        check(book.tasks[0].scheduled == scheduled && book.tasks[0].due > scheduled,
              "Memo actual snooze does not shift series anchor");
        book.tasks[0].due = time(nullptr) - 1;
        updateTasks(0);
        check(textOf(item(Ack)) == L"跳过本次", "Memo recurring reminder explains its skip button");
        click(Date);
        changeTask(Finish);
        auto next = book.tasks[0].due;
        check(schedule::open && schedule::candidate() == next, "Memo unchanged picker follows recurring rollover");
        click(schedule::Cancel);
        check(next > time(nullptr) && chosenTime() == next && !book.tasks[0].done,
              "Memo renewal updates a concurrently open editor");
        submit();
        check(readBook().tasks[0].due == next && book.tasks[0].title == L"修改后 ABC",
              "Memo stale title edit cannot roll back the next reminder");
    }
    openSearch();
    SetWindowTextW(item(Query), L"abc");
    int hits = int(SendMessageW(item(Entries), LB_GETCOUNT, 0, 0));
    check(hits > 0 && searching && textOf(item(Body)).find(L"ABC") != W::npos,
          "Memo native search displays matching text");
    openResult();
    check(!searching && historyOpen && textOf(item(Body)).find(L"ABC") != W::npos,
          "Memo search opens the matching day and entry");
    openReview();
    check(reviewing && IsWindowVisible(item(Body)) && !IsWindowVisible(item(Entries)) &&
              textOf(item(Body)).find(L"已完成") != W::npos,
          "Memo review page shows readable summary instead of overlapping controls");
    SetWindowTextW(item(Body), L"短短的一行。");
    RedrawWindow(item(Body), nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    check(!(GetWindowLongW(item(Body), GWL_STYLE) & WS_VSCROLL),
          "Memo hides inactive scrollbars for short notes");
    SetWindowTextW(item(Body), W(2100, L'文').c_str());
    RedrawWindow(item(Body), nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    check((GetWindowLongW(item(Body), GWL_STYLE) & WS_VSCROLL) != 0, "Memo restores scrolling on long notes");
    setPage(false);
    book.tasks.insert(book.tasks.begin(), Task{L"圆圈测试"});
    updateTasks(0);
    auto list = item(List);
    LPARAM point = MAKELPARAM(scale(list, 20), scale(list, 24));
    SendMessageW(list, WM_LBUTTONDOWN, MK_LBUTTON, point);
    SendMessageW(list, WM_LBUTTONUP, 0, point);
    check(book.tasks[0].done && readBook().tasks[0].done, "Memo clicking checkbox persists completion");
    SendMessageW(list, WM_LBUTTONDOWN, MK_LBUTTON, point);
    SendMessageW(list, WM_LBUTTONUP, 0, MAKELPARAM(scale(list, 85), scale(list, 24)));
    check(book.tasks[0].done, "Memo dragging off checkbox cancels the toggle");
    SendMessageW(list, WM_LBUTTONDOWN, MK_LBUTTON, point);
    SendMessageW(list, WM_LBUTTONUP, 0, point);
    check(!book.tasks[0].done && book.journal.back().action == L"重开",
          "Memo checking completed item reopens it");
    // Exercise the actual native hit targets and drag messages, with isolated data.
    auto swipe = [](HWND h, int x, int y, int dx, int dy) {
        auto point = [&](int a, int b) { return MAKELPARAM(scale(h, a), scale(h, b)); };
        SendMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, point(x, y));
        SendMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, point(x + dx, y + dy));
        SendMessageW(h, WM_LBUTTONUP, 0, point(x + dx, y + dy));
    };
    auto bounds = [](HWND child) {
        RECT r{};
        GetWindowRect(child, &r);
        MapWindowPoints(nullptr, GetParent(child), reinterpret_cast<POINT *>(&r), 2);
        return r;
    };
    position(board, {0, 0}, true);
    Grid startGrid(board);
    auto prevHeight = bounds(item(Note)).bottom;
    swipe(board, 200, startGrid.split, 0, 24);
    check(bounds(item(Note)).bottom > prevHeight && bounds(item(List)).top > bounds(item(Note)).bottom,
          "Memo split drag grows note without crossing tasks");
    swipe(board, book.panel.w - 12, book.panel.h - 12, -120, -170);
    check(book.panel.w == 376 && book.panel.h == 480 && bounds(item(List)).bottom < bounds(item(Toggle)).top,
          "Memo resize grip clamps to usable minimum");
    int ratio = book.noteShare;
    setPage(true);
    swipe(board, 170, Grid(board).split, 0, -30);
    check(book.noteShare == ratio && book.historyShare < 632 &&
              bounds(item(Entries)).bottom < bounds(item(Body)).top,
          "Memo independent history divider");
    check(flush() && readBook().panel.w == 376 && readBook().historyShare == book.historyShare,
          "Memo remembers expanded layout");
    SendMessageW(GetDlgItem(board, Fold), BM_CLICK, 0, 0);
    check(compact(board) && extent(board).h == 38 && GetFocus() == board &&
              (GetWindowLongW(board, GWL_EXSTYLE) & WS_EX_TOPMOST),
          "Memo board collapses to topmost strip");
    swipe(board, 56, 15, 15, 6);
    check(compact(board), "Memo dragging strip does not expand it");
    swipe(board, 56, 15, 0, 0);
    check(!compact(board) && historyOpen && extent(board).w == 376 &&
              !(GetWindowLongW(board, GWL_EXSTYLE) & WS_EX_TOPMOST),
          "Memo strip restores page, pin state and size");
    setPage(false);
    quickNote();
    SetWindowTextW(item(Input), L"草稿 ABC");
    SendMessageW(item(Input), EM_SETSEL, 1, 3);
    SendMessageW(GetDlgItem(editor, Fold), BM_CLICK, 0, 0);
    check(compact(editor) && hasDraft() && !taskMode, "Memo quick draft stays unsent in strip");
    quickNote();
    check(!compact(editor) && textOf(item(Input)) == L"草稿 ABC" &&
              SendMessageW(item(Input), EM_GETSEL, 0, 0) == MAKELONG(1, 3),
          "Memo hotkey restores selected draft text");
    SendMessageW(item(Mode), BM_CLICK, 0, 0);
    SetWindowTextW(item(Repeat), L"17");
    click(Date);
    auto normal = book.composer;
    book.composer = {376, 374};
    position(editor, {0, 0}, true);
    check(bounds(item(schedule::FirstDay + 6)).right < bounds(item(schedule::Hour)).left &&
              bounds(item(schedule::Hour)).right < bounds(item(schedule::Minute)).left &&
              bounds(item(schedule::LastQuarter)).bottom < bounds(item(schedule::Apply)).top &&
              bounds(item(schedule::LastDay)).bottom < bounds(item(schedule::Apply)).top,
          "Memo picker controls stay separate at the minimum editor size");
    book.composer = normal;
    position(editor, {0, 0}, true);
    click(schedule::Tomorrow);
    click(schedule::Quarter + 2);
    auto picked = schedule::candidate();
    fold(editor, true);
    fold(editor, false);
    check(schedule::open && schedule::candidate() == picked && textOf(item(Input)) == L"草稿 ABC",
          "Memo picker survives folding without losing time or title");
    click(schedule::Apply);
    auto due = chosenTime();
    check(!schedule::open && due == picked && textOf(item(Repeat)) == L"17",
          "Memo applying a time preserves the draft recurrence");
    SendMessageW(item(Alarm), BM_CLICK, 0, 0);
    check(!chosenTime() && !IsWindowVisible(item(Repeat)) && !IsWindowVisible(item(Date)),
          "Memo alarm switch disables both fields");
    SendMessageW(item(Alarm), BM_CLICK, 0, 0);
    swipe(editor, book.composer.w - 12, book.composer.h - 12, 60, 50);
    check(bounds(item(Input)).bottom < bounds(item(Date)).top &&
              bounds(item(Repeat)).bottom < bounds(item(Submit)).top && book.composer.w > 408,
          "Memo composer reflows date, recurrence and save");
    fold(editor, true);
    check(taskMode && compact(editor) && checkpoint() && readBook().recovery->repeatText == L"17",
          "Memo folded task checkpoints with interval");
    swipe(editor, 32, 15, 0, 0);
    check(!compact(editor) && chosenTime() == due && textOf(item(Repeat)) == L"17",
          "Memo task restores due and repeat");
    SendMessageW(item(Alarm), BM_CLICK, 0, 0);
    submit();
    check(!readBook().tasks[0].due && !readBook().tasks[0].repeat,
          "Memo disabled reminder never saves hidden recurrence");
    auto savedMotion = cfg.motion;
    cfg.motion = false;
    surfaceOf(board).began = 0;
    animate(board);
    check(motion(board) == 1, "Memo motion preference disables flurry");
    cfg.motion = savedMotion;
    surfaceOf(board).began = GetTickCount64() - 340;
    check(motion(board) > .45f && motion(board) < .6f, "Memo window animation has intermediate frames");
    surfaceOf(board).began = GetTickCount64() - 750;
    SendMessageW(board, WM_TIMER, motionTimer, 0);
    check(!surfaceOf(board).began && motion(board) == 1, "Memo animation timer stops after transition");
    auto noon = at(2027, 6, 21, 12);
    quickNote();
    auto focus = GetFocus();
    showBubble(BubbleType::Action, L"测试", noon);
    check(IsWindowVisible(bubble) && GetFocus() == focus &&
              (GetWindowLongW(bubble, GWL_EXSTYLE) & WS_EX_NOACTIVATE),
          "Memo companion bubble does not steal keyboard focus");
    ShowWindow(bubble, SW_HIDE);
    showBubble(BubbleType::Action, L"深夜", noon + 12 * 3600);
    check(!IsWindowVisible(bubble), "Memo quiet hours suppress nonessential bubbles");
    focusCommand();
    check(book.focusUntil > time(nullptr) + 1490 && readBook().focusUntil == book.focusUntil,
          "Memo starts a persisted 25-minute focus");
    routineTick(book.focusUntil);
    check(book.focusReady && IsWindowVisible(bubble) && bubbleType == BubbleType::Rest && GetFocus() == focus,
          "Memo persistent rest notification preserves draft focus");
    SendMessageW(bubble, WM_CLOSE, 0, 0);
    check(!book.focusReady && !readBook().focusReady && !IsWindowVisible(bubble),
          "Memo dismissing rest persists across restart");
    closeEditor();
    ShowWindow(board, SW_HIDE);
    ShowWindow(bar, SW_HIDE);
    backupAfter = 0;
}
} // namespace memo
