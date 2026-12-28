#pragma once
#include "memo_routine.hpp"
#include <commctrl.h>

namespace memo {
enum Id {
    Note = 200,
    Pin,
    Hide,
    Quick,
    Add,
    List,
    Toggle,
    Edit,
    Remove,
    Input,
    Mode,
    Date,
    Submit,
    Later,
    Finish,
    Ack,
    ViewTask,
    Timeline,
    Talk,
    PreviousDay,
    NextDay,
    Today,
    Entries,
    Body,
    ExportDay,
    Agenda,
    Archive,
    Query,
    Month,
    Repeat,
    Fold,
    Alarm,
    Choices
};
constexpr int width = 408, alertHeight = 234;
constexpr unsigned background = 0xe2f0ff, ink = 0x203956, muted = 0x526d8b;
constexpr UINT_PTR saveTimer = 1, clockTimer = 2;
HWND board{}, editor{}, alert{};
Book book;
bool failed = false, dirty = false, changing = false, taskMode = false;
int editing = -1, ringing = -1;
time_t initialDue = 0;
W initialRepeat;
bool searching = false, reviewing = false;
ULONGLONG backupAfter = 0;
bool backupAll = true, backupError = false;
extern HWND bubble;
void actionReply(const W &line, Reply kind);
void queueBackup() {
    if (book.autoBackup && !backupAfter)
        backupAfter = GetTickCount64() + 5000;
}
W alertLine, todayKey;
HFONT typeface[3]{};
Brief brief;
int currentPortrait() {
    return companionPortrait(cfg, ringing >= 0, IsWindowVisible(editor), showing(Reply::Cleared));
}
void redrawFaces() {
    for (HWND h : {bar, board, editor, alert})
        if (h)
            InvalidateRect(h, nullptr, FALSE);
}

bool owns(HWND h) {
    auto root = GetAncestor(h, GA_ROOT);
    return root && (root == board || root == editor || root == alert || root == bubble);
}
HWND item(int id) {
    return GetDlgItem(id == Fold       ? board
                      : id >= Repeat   ? editor
                      : id >= Timeline ? board
                      : id >= Later    ? alert
                      : id >= Input    ? editor
                                       : board,
                      id);
}
W textOf(HWND h) {
    W s(GetWindowTextLengthW(h) + 1, 0);
    s.resize(GetWindowTextW(h, s.data(), int(s.size())));
    return s;
}
int selection() {
    return int(SendMessageW(item(List), LB_GETCURSEL, 0, 0));
}
int pendingCount() {
    return int(count_if(book.tasks.begin(), book.tasks.end(), [](const Task &t) { return !t.done; }));
}
int scale(HWND h, int v) {
    return MulDiv(v, GetDpiForWindow(h), 96);
}

bool alarmOn = true;
void changed();
} // namespace memo
#include "memo_layout.hpp"
namespace memo {
void syncBrief(time_t now) {
    brief = summarize(book, now);
    W label = L"今日 " + to_wstring(brief.today.size());
    if (!brief.yesterday.empty())
        label += L" · 昨日 " + to_wstring(brief.yesterday.size());
    else
        label += L" 件";
    SetWindowTextW(item(Agenda), (label + L"  ›").c_str());
    InvalidateRect(board, nullptr, FALSE);
}
bool flush() {
    KillTimer(board, saveTimer);
    if (!dirty)
        return true;
    if (!writeBook(book)) {
        failed = true;
        SetTimer(board, saveTimer, 5000, nullptr);
        InvalidateRect(board, nullptr, FALSE);
        return false;
    }
    queueBackup();
    failed = dirty = false;
    if (!brief.activeToday && !book.journal.empty() && book.journal.back().when.starts_with(brief.day))
        syncBrief(time(nullptr));
    InvalidateRect(board, nullptr, FALSE);
    return true;
}
void welcome(time_t now) {
    syncBrief(now);
    auto previous = book.lastActive;
    auto scene = visit(book, brief, now);
    if (!scene.empty())
        respond(rei::say(scene, book.journal.size()), scene == "carry" ? Reply::Carry : Reply::Greeting);
    else if (showing(Reply::Carry) || showing(Reply::Greeting))
        responseUntil = 0;
    // Persist a new greeting immediately. Avoid rewriting the journal on rapid reopens.
    if (!scene.empty() || !previous || now < previous || now - previous >= 900) {
        dirty = true;
        flush();
    }
    redrawFaces();
}
void changed() {
    dirty = true;
    InvalidateRect(board, nullptr, FALSE);
    if (!SetTimer(board, saveTimer, 450, nullptr))
        flush();
}
bool commit(Book candidate, HWND owner) {
    if (!writeBook(candidate)) {
        MessageBoxW(owner, L"保存失败，请检查磁盘空间和目录权限。内容仍保留在窗口里。", L"零语 Memo",
                    MB_ICONERROR);
        return false;
    }
    book = std::move(candidate);
    queueBackup();
    syncBrief(time(nullptr));
    failed = dirty = false;
    KillTimer(board, saveTimer);
    InvalidateRect(board, nullptr, FALSE);
    return true;
}
void entryDetail() {
    HWND list = item(Entries);
    auto selected = SendMessageW(list, LB_GETCURSEL, 0, 0);
    auto i = size_t(SendMessageW(list, LB_GETITEMDATA, selected, 0));
    W text;
    if (i < book.journal.size()) {
        const auto &entry = book.journal[i];
        text = entry.text;
        if (!entry.reply.empty())
            text += L"\r\n\r\n绫波丽　" + entry.reply;
    }
    SetWindowTextW(item(Body), text.c_str());
}
void loadDay(W day) {
    journalDay = std::move(day);
    HWND list = item(Entries);
    ShowWindow(item(Query), searching ? SW_SHOWNA : SW_HIDE);
    ShowWindow(item(Month), searching ? SW_SHOWNA : SW_HIDE);
    for (auto id : {PreviousDay, NextDay})
        ShowWindow(item(id), searching || reviewing ? SW_HIDE : SW_SHOWNA);
    SetWindowTextW(item(Archive), searching ? L"退出搜索" : L"搜档案");
    SetWindowTextW(item(ExportDay), searching   ? L"打开选中日期"
                                    : reviewing ? L"导出回顾 MD"
                                                : L"导出当日 MD");
    SetWindowTextW(item(Today), reviewing ? L"今日时间线" : L"回到今天");
    if (reviewing) {
        ShowWindow(list, SW_HIDE);
        ShowWindow(item(Body), SW_SHOWNA);
        EnableWindow(item(Today), TRUE);
        EnableWindow(item(ExportDay), TRUE);
        SetWindowTextW(item(Body), reviewOf(book, journalDay).text.c_str());
        InvalidateRect(board, nullptr, FALSE);
        return;
    }
    W query = searching ? trim(textOf(item(Query))) : W{};
    W month = searching && SendMessageW(item(Month), CB_GETCURSEL, 0, 0) > 0 ? textOf(item(Month)) : W{};
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    int last = -1;
    for (size_t i = 0; i < book.journal.size(); ++i) {
        auto &entry = book.journal[i];
        if (searching ? !matchesEntry(entry, month, query) : !entry.when.starts_with(journalDay))
            continue;
        last = int(SendMessageW(list, LB_ADDSTRING, 0, LPARAM(entry.action.c_str())));
        if (last >= 0)
            SendMessageW(list, LB_SETITEMDATA, last, i);
    }
    SendMessageW(list, LB_SETCURSEL, last, 0);
    auto today = dayOf(time(nullptr));
    EnableWindow(item(PreviousDay), !adjacentDay(book, journalDay, -1, today).empty());
    EnableWindow(item(NextDay), !adjacentDay(book, journalDay, 1, today).empty());
    EnableWindow(item(Today), searching || today != journalDay);
    EnableWindow(item(ExportDay), last >= 0);
    for (auto id : {Entries, Body})
        ShowWindow(item(id), last >= 0 ? SW_SHOWNA : SW_HIDE);
    entryDetail();
    InvalidateRect(board, nullptr, FALSE);
}
void setPage(bool history) {
    historyOpen = history;
    reviewing = false;
    layout(board);
    searching = false;
    ShowWindow(item(Month), SW_HIDE);
    ShowWindow(item(Query), SW_HIDE);
    for (auto id : {Note, Quick, Add, List, Toggle, Edit, Remove, Talk, Agenda})
        ShowWindow(item(id), history || (id == List && book.tasks.empty()) ? SW_HIDE : SW_SHOWNA);
    for (auto id : {PreviousDay, NextDay, Today, Entries, Body, ExportDay, Archive})
        ShowWindow(item(id), history ? SW_SHOWNA : SW_HIDE);
    SetWindowTextW(item(Timeline), history ? L"回便签" : L"时间线");
    if (history)
        loadDay(dayOf(time(nullptr)));
    InvalidateRect(board, nullptr, FALSE);
}
void showBoard(bool history = false) {
    fold(board, false);
    if (!history)
        welcome(time(nullptr));
    setPage(history);
    RECT r{};
    GetWindowRect(board, &r);
    position(board, {r.left, r.top});
    ShowWindow(board, SW_SHOW);
    SetForegroundWindow(board);
    SetFocus(history ? item(Timeline) : item(Note));
}
void openReview() {
    showBoard(true);
    reviewing = true;
    layout(board);
    loadDay(dayOf(time(nullptr)));
    SetFocus(item(Body));
}
void openSearch() {
    showBoard(true);
    auto combo = item(Month);
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    SendMessageW(combo, CB_ADDSTRING, 0, LPARAM(L"全部月份"));
    set<W, greater<W>> months;
    for (auto &e : book.journal)
        months.insert(e.when.substr(0, 7));
    for (auto &month : months)
        SendMessageW(combo, CB_ADDSTRING, 0, LPARAM(month.c_str()));
    SendMessageW(combo, CB_SETCURSEL, 0, 0);
    SetWindowTextW(item(Query), L"");
    searching = true;
    loadDay(journalDay);
    SetFocus(item(Query));
}
void openResult() {
    auto list = item(Entries);
    auto row = SendMessageW(list, LB_GETCURSEL, 0, 0);
    auto i = size_t(SendMessageW(list, LB_GETITEMDATA, row, 0));
    if (i >= book.journal.size())
        return;
    searching = false;
    loadDay(book.journal[i].when.substr(0, 10));
    for (int n = 0; n < SendMessageW(list, LB_GETCOUNT, 0, 0); ++n)
        if (size_t(SendMessageW(list, LB_GETITEMDATA, n, 0)) == i) {
            SendMessageW(list, LB_SETCURSEL, n, 0);
            break;
        }
    entryDetail();
    SetFocus(list);
}
void talk(int choice) {
    static const wchar_t *prompts[] = {L"有点累了。", L"从哪里开始呢？", L"陪我一会儿。",
                                       L"今天就到这里吧。"};
    static const char *keys[] = {"tired", "begin", "stay", "end"};
    if (!choice) {
        auto m = CreatePopupMenu();
        for (int i = 0; i < int(size(prompts)); ++i)
            AppendMenuW(m, MF_STRING, i + 1, prompts[i]);
        RECT r{};
        GetWindowRect(item(Talk), &r);
        choice = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTALIGN, r.right, r.bottom, 0, board, nullptr);
        DestroyMenu(m);
    }
    if (choice < 1 || choice > int(size(prompts)))
        return;
    Book next = book;
    record(next, L"对话", prompts[choice - 1], keys[choice - 1]);
    if (commit(std::move(next), board)) {
        actionReply(book.journal.back().reply, Reply::Action);
    }
}
void actions() {
    int i = selection();
    for (auto id : {Toggle, Edit, Remove})
        EnableWindow(item(id), i >= 0);
    SetWindowTextW(item(Toggle), i >= 0 && book.tasks[i].done ? L"重新打开" : L"标为完成");
}
void locateTask(uint64_t id) {
    auto it = find_if(book.tasks.begin(), book.tasks.end(), [id](const Task &t) { return t.id == id; });
    if (it == book.tasks.end() || it->done)
        return;
    SendMessageW(item(List), LB_SETCURSEL, it - book.tasks.begin(), 0);
    actions();
    SetFocus(item(List));
}
void showAgenda() {
    syncBrief(time(nullptr));
    auto menu = CreatePopupMenu();
    if (!menu)
        return;
    vector<uint64_t> ids;
    auto group = [&](W name, const vector<int> &rows) {
        AppendMenuW(menu, MF_DISABLED, 0, (name + L"  ·  " + to_wstring(rows.size()) + L" 件未完成").c_str());
        for (int i : rows) {
            const auto &task = book.tasks[i];
            W label;
            for (wchar_t ch : briefTitle(task)) {
                if (ch == L'&')
                    label += L'&';
                label += ch;
            }
            ids.push_back(task.id);
            AppendMenuW(menu, MF_STRING, ids.size(), label.c_str());
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    };
    group(L"今日定时", brief.today);
    if (!brief.yesterday.empty())
        group(L"昨日留下", brief.yesterday);
    AppendMenuW(menu, MF_STRING, ids.size() + 1, L"＋ 新建待办…");
    RECT r{};
    GetWindowRect(item(Agenda), &r);
    auto choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTALIGN, r.right, r.bottom, 0, board, nullptr);
    DestroyMenu(menu);
    // A timer or the separate editor may have changed the list during TrackPopupMenu.
    if (choice > 0 && size_t(choice) <= ids.size())
        locateTask(ids[choice - 1]);
    else if (size_t(choice) == ids.size() + 1)
        SendMessageW(item(Add), BM_CLICK, 0, 0);
}
void refresh(int index) {
    HWND list = item(List);
    ShowWindow(list, historyOpen || book.tasks.empty() ? SW_HIDE : SW_SHOWNA);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    for (auto &task : book.tasks)
        SendMessageW(list, LB_ADDSTRING, 0, LPARAM(task.title.c_str()));
    SendMessageW(list, LB_SETCURSEL, min(index, int(book.tasks.size()) - 1), 0);
    actions();
    InvalidateRect(board, nullptr, FALSE);
    InvalidateRect(bar, nullptr, FALSE);
}
void checkDue() {
    if (ringing >= 0 || IsWindowVisible(overlay))
        return;
    ringing = book.nextDue(time(nullptr));
    if (ringing < 0)
        return;
    auto &t = book.tasks[ringing];
    ShowWindow(bubble, SW_HIDE);
    SetWindowTextW(item(Ack), t.repeat ? L"跳过本次" : L"知道了");
    if (!t.announced) {
        t.announced = true;
        record(book, L"提醒", taskText(t), time(nullptr) - t.due > 60 ? "overdue" : "remind");
        alertLine = book.journal.back().reply;
        dirty = true;
        memo::flush();
    } else
        alertLine = rei::say(time(nullptr) - t.due > 60 ? "overdue" : "remind");
    if (historyOpen)
        loadDay(journalDay);
    redrawFaces();
    InvalidateRect(item(List), nullptr, FALSE);
    POINT p{};
    GetCursorPos(&p);
    position(alert, p);
    InvalidateRect(alert, nullptr, FALSE);
    ShowWindow(alert, SW_SHOWNOACTIVATE);
}
void updateTasks(int index) {
    ShowWindow(alert, SW_HIDE);
    ringing = -1;
    refresh(index);
    checkDue();
    if (historyOpen)
        loadDay(journalDay);
}
} // namespace memo
#include "memo_extras.hpp"
namespace memo {
void syncAlarm() {
    if (schedule::open)
        return;
    ShowWindow(item(Date), taskMode && alarmOn ? SW_SHOWNA : SW_HIDE);
    for (auto id : {Repeat, Choices})
        ShowWindow(item(id), taskMode && alarmOn ? SW_SHOWNA : SW_HIDE);
    ShowWindow(item(Alarm), taskMode ? SW_SHOWNA : SW_HIDE);
    SetWindowTextW(item(Alarm), alarmOn ? L"关闭提醒" : L"开启提醒");
    InvalidateRect(editor, nullptr, FALSE);
}
void setMode(bool task) {
    if (taskMode != task) {
        taskMode = task;
        layout(editor);
    }
    syncAlarm();
    ShowWindow(item(Mode), editing >= 0 ? SW_HIDE : SW_SHOWNA);
    SetWindowTextW(item(Mode), task ? L"改为速记" : L"改为待办");
    SetWindowTextW(item(Submit), task ? L"保存待办" : L"追加到便签");
    InvalidateRect(editor, nullptr, FALSE);
}
time_t chosenTime() {
    return alarmOn ? schedule::due : 0;
}
void setTime(time_t due) {
    bool follow = schedule::open && schedule::candidate() == schedule::due;
    schedule::due = (due ? due : time(nullptr) + 1800) / 60 * 60;
    SetWindowTextW(item(Date), stamp(schedule::due).c_str());
    if (follow)
        schedule::fill(schedule::due);
    alarmOn = due != 0;
    syncAlarm();
}
bool hasDraft() {
    if (!IsWindowVisible(editor))
        return false;
    return (taskMode && (chosenTime() != initialDue || textOf(item(Repeat)) != initialRepeat)) ||
           textOf(item(Input)) != (editing < 0 ? W{} : book.tasks[editing].title);
}
void compose(bool task, int index = -1, const Draft *restore = nullptr) {
    if (compact(editor) && IsWindowVisible(editor) &&
        (hasDraft() || book.recovery || (taskMode == task && editing == index))) {
        fold(editor, false);
        SetForegroundWindow(editor);
        return;
    }
    fold(editor, false);
    if (schedule::open) {
        SetForegroundWindow(editor);
        return;
    }
    if (!IsWindowVisible(editor) || (!hasDraft() && !book.recovery)) {
        editing = index;
        setTime(index < 0 ? time(nullptr) + 1800 : book.tasks[index].due);
        initialDue = chosenTime();
        initialRepeat = repeatLabel(index < 0 ? Recurrence{} : book.tasks[index].repeat);
        SetWindowTextW(item(Repeat), restore && !restore->repeatText.empty() ? restore->repeatText.c_str()
                                                                             : initialRepeat.c_str());
        if (restore && task) {
            setTime(restore->due);
            if (index < 0 && restore->text.empty())
                initialDue = -1;
        }
        SetWindowTextW(item(Input), restore     ? restore->text.c_str()
                                    : index < 0 ? L""
                                                : book.tasks[index].title.c_str());
        setMode(task);
        POINT p{};
        GetCursorPos(&p);
        position(editor, p, true);
        ShowWindow(editor, SW_SHOW);
    }
    SetForegroundWindow(editor);
    SetFocus(item(Input));
    SendMessageW(item(Input), EM_SETSEL, -1, -1);
}
void quickNote() {
    compose(false);
}
// Save unsent text separately on logoff. Never create a real task from a draft.
bool checkpoint() {
    if (!hasDraft())
        return flush();
    Draft draft{textOf(item(Input)), taskMode, editing, taskMode ? chosenTime() : 0};
    if (taskMode)
        draft.repeatText = textOf(item(Repeat));
    if (draft.due < 0)
        return false;
    book.recovery = std::move(draft);
    if (!writeBook(book))
        return false;
    queueBackup();
    KillTimer(board, saveTimer);
    failed = dirty = false;
    return true;
}
bool closeEditor() {
    if (!IsWindowVisible(editor))
        return true;
    fold(editor, false);
    if (schedule::open)
        schedule::show(false);
    if (hasDraft() &&
        MessageBoxW(editor, L"放弃这次未保存的输入？", L"零语 Memo", MB_YESNO | MB_DEFBUTTON2) != IDYES)
        return false;
    if (book.recovery) {
        Book next = book;
        next.recovery.reset();
        if (!commit(std::move(next), editor))
            return false;
    }
    ShowWindow(editor, SW_HIDE);
    editing = -1;
    return true;
}
bool canExit() {
    if (!closeEditor())
        return false;
    if (flush()) {
        if (book.autoBackup && backupAfter && !makeBackup(backupAll)) {
            if (MessageBoxW(mainWin, L"便签已保存，但备份失败。仍要退出吗？", L"零语 Memo",
                            MB_YESNO | MB_DEFBUTTON2) != IDYES)
                return false;
        }
        return true;
    }
    showBoard();
    MessageBoxW(board, L"便签尚未保存，已取消退出。请检查磁盘空间或复制内容备份。", L"零语 Memo",
                MB_ICONERROR);
    return false;
}
void submit() {
    W text = textOf(item(Input));
    if (trim(text).empty()) {
        SetFocus(item(Input));
        return;
    }
    Book next = book;
    int i = editing;
    if (taskMode) {
        text = trim(text);
        time_t due = chosenTime();
        bool same = i >= 0 && due && due / 60 == next.tasks[i].due / 60;
        auto parsed = alarmOn ? parseRepeat(textOf(item(Repeat))) : Recurrence{};
        if (!parsed || (*parsed && !due)) {
            MessageBoxW(editor, L"请选择重复周期，或输入 1–999 小时（如 3h）或 1–365 天（如 3）。",
                        L"零语 Memo", MB_ICONINFORMATION);
            SetFocus(item(Repeat));
            SendMessageW(item(Repeat), EM_SETSEL, 0, -1);
            return;
        }
        auto repeat = *parsed;
        if (repeat.days == -1 && due > 0 && (!same || next.tasks[i].repeat.days != -1) &&
            (localTime(due).wDayOfWeek == 0 || localTime(due).wDayOfWeek == 6)) {
            MessageBoxW(editor, L"请将工作日的首次提醒设在周一至周五。", L"零语 Memo", MB_ICONINFORMATION);
            return;
        }
        if (due < 0 || (due && !same && due <= time(nullptr))) {
            MessageBoxW(editor, L"请选择未来的提醒时间，或关闭提醒开关。", L"零语 Memo", MB_ICONINFORMATION);
            return;
        }
        bool creating = i < 0;
        if (creating) {
            next.tasks.insert(next.tasks.begin(), Task{text, due});
            next.tasks.front().createdDay = dayOf(time(nullptr));
            i = 0;
        } else {
            auto &t = next.tasks[i];
            t.title = text;
            if (!same) {
                t.due = due;
                t.acknowledged = false;
                t.announced = false;
                // Only an explicit reopen may undo completion in another window.
            }
        }
        if (!same || next.tasks[i].repeat != repeat)
            next.tasks[i].scheduled = due;
        next.tasks[i].repeat = repeat;
        if (creating || next.tasks[i].title != book.tasks[i].title ||
            next.tasks[i].due != book.tasks[i].due || repeat != book.tasks[i].repeat)
            record(next, creating ? L"新建" : L"修改", taskText(next.tasks[i]),
                   creating ? "created" : "changed");
    } else {
        next.append(text);
        record(next, L"速记", text, "saved");
    }
    next.recovery.reset();
    auto fresh = next.journal.size() > book.journal.size();
    if (!commit(std::move(next), editor))
        return;
    if (fresh)
        actionReply(book.journal.back().reply);
    ShowWindow(editor, SW_HIDE);
    editing = -1;
    if (taskMode)
        updateTasks(i);
    else {
        changing = true;
        SetWindowTextW(item(Note), book.note.c_str());
        changing = false;
        SendMessageW(item(Note), EM_SETSEL, book.note.size(), book.note.size());
        SendMessageW(item(Note), EM_SCROLLCARET, 0, 0);
        if (historyOpen)
            loadDay(journalDay);
    }
}
void changeTask(int id) {
    bool reminder = id == Ack || id == Finish || id == Later;
    int i = reminder ? ringing : selection();
    if (i < 0)
        return;
    if (i == editing && !reminder) {
        fold(editor, false);
        SetForegroundWindow(editor);
        return;
    }
    if (id == Remove) {
        auto target = book.tasks[i].id;
        auto question = L"删除这条待办？\n\n" + book.tasks[i].title.substr(0, 100);
        if (MessageBoxW(board, question.c_str(), L"零语 Memo", MB_YESNO | MB_DEFBUTTON2) != IDYES)
            return;
        // The independent editor may have inserted a row while the prompt was open.
        auto it = find_if(book.tasks.begin(), book.tasks.end(), [target](auto &t) { return t.id == target; });
        if (it == book.tasks.end())
            return;
        i = int(it - book.tasks.begin());
        if (i == editing)
            return;
    }
    Book next = book;
    bool rolled = false;
    auto &t = next.tasks[i];
    if (id == Remove) {
        record(next, L"删除", t.title, "remove");
        if (next.recovery && next.recovery->index > i)
            --next.recovery->index;
        next.tasks.erase(next.tasks.begin() + i);
    } else if (id == Later) {
        t.due = time(nullptr) + 600;
        t.announced = false;
        record(next, L"推迟", taskText(t), "later");
        if (next.recovery && next.recovery->index == i && next.recovery->due == initialDue)
            next.recovery->due = t.due / 60 * 60;
    } else if (t.repeat && !t.done) {
        if (!advanceOccurrence(next, i, id == Ack, time(nullptr))) {
            MessageBoxW(reminder ? alert : board, L"无法计算下一次日期，请先修改重复设置。", L"零语 Memo",
                        MB_ICONERROR);
            return;
        }
        rolled = true;
        if (next.recovery && next.recovery->index == i && next.recovery->due == initialDue)
            next.recovery->due = t.due;
    } else if (id == Ack) {
        t.acknowledged = true;
        record(next, L"已读", t.title, "ack");
    } else {
        t.done = !t.done;
        record(next, t.done ? L"完成" : L"重开", t.title,
               !t.done               ? "reopen"
               : pendingCount() == 1 ? "clear"
                                     : "done");
        if (t.due <= time(nullptr))
            t.acknowledged = true;
    }
    if (!commit(std::move(next), reminder ? alert : board))
        return;
    const bool allDone = book.journal.back().action == L"完成" && pendingCount() == 0;
    W savedReply = book.journal.back().reply;
    if (id == Remove && editing > i)
        --editing;
    if ((id == Later || rolled) && editing == i) {
        if (chosenTime() == initialDue)
            setTime(book.tasks[i].due);
        initialDue = book.tasks[i].due / 60 * 60;
    }
    updateTasks(reminder ? selection() : i);
    actionReply(savedReply, allDone ? Reply::Cleared : Reply::Action);
}

void paint(HWND h, HDC dc) {
    RECT r{};
    GetClientRect(h, &r);
    glassDC(dc, r, GetDpiForWindow(h), [&](Glass &g) {
        g.d->Clear(ColorF(background));
        skin::typography(g);
        Grid a(h);
        int x = a.dx, y = a.dy, t = a.shift;
        float phase = motion(h);
        if (compact(h)) {
            g.d->Clear(ColorF(0x94b7e3));
            g.box(1, 1, 146, 36, 18, 0xf1f8ff);
            g.box(6, 5, 28, 28, 14, skin::cobalt);
            skin::icon(g, h == board ? Note : taskMode ? Toggle : Quick, 20, 19, skin::white);
            W name = h == board ? (historyOpen ? L"记录" : L"便签") : taskMode ? L"待办" : L"速记";
            g.text(name, 41, 8, 42, 14, ink, true);
            W state = h == board ? (failed ? L"未保存" : to_wstring(pendingCount()) + L" 项")
                                 : (hasDraft() ? L"草稿" : L"展开");
            g.text(state, 77, 10, 43, 12, failed && h == board ? skin::rose : muted);
            float cy = 17 + 3 * (1 - phase);
            g.stroke(123, cy, 128, cy + 5, skin::cobalt, 1.7f);
            g.stroke(128, cy + 5, 133, cy, skin::cobalt, 1.7f);
            g.box(46, 33, 56 * phase, 2, 1, 0x9dbfec);
            return;
        }
        if (h == editor && schedule::open) {
            schedule::paint(g);
            return;
        }
        skin::sky(g, a.w, h == alert && ringing >= 0 ? dayOf(book.tasks[ringing].due) : W{});
        W title = h == board     ? (reviewing     ? L"睡前回顾"
                                    : searching   ? L"记忆档案"
                                    : historyOpen ? L"每日记录"
                                                  : L"桌面便签")
                  : h == alert   ? L"到点提醒"
                  : editing >= 0 ? L"编辑待办"
                  : taskMode     ? L"新建待办"
                                 : L"悬浮速记";
        skin::heading(g, title);
        // Small snow flurry on open, restore and mode changes. No perpetual repaint loop.
        if (phase < 1) {
            if (h != alert)
                g.dot(135 + 40 * phase, 22, 2.7f, 2.7f, skin::cobalt);
        }
        if (phase < 1)
            for (int i = 0; i < 14; ++i) {
                float px = a.w - 197 + (i * 47) % 180 + 6 * sinf(phase * 5 + i);
                float py = 43 + (i * 31) % 65 + phase * 26;
                float r = (1.3f + i % 3 * .5f) * sinf(phase * 3.14159f);
                g.dot(px, py, r, r, skin::white);
            }
        if (h != alert) {
            for (int i = 0; i < 3; ++i)
                g.stroke(a.w - 21 + 4 * i, a.h - 7, a.w - 7, a.h - 21 + 4 * i, 0x8faed2, 1.3f);
        }
        if (h == board && !reviewing)
            g.box(a.w / 2 - 20, a.split - 1.5f, 40, 3, 1.5f, 0x93b5df);
        W line = h == alert    ? alertLine
                 : h == editor ? rei::say(taskMode ? "task" : "quick", book.journal.size())
                               : voice(time(nullptr));
        if (h == board && historyOpen)
            line = rei::say(SendMessageW(item(Entries), LB_GETCOUNT, 0, 0) ? "history" : "empty",
                            book.journal.size());
        if (h == board && searching)
            line = L"按月份或关键词查找。双击打开当天。";
        if (h == board && reviewing)
            line = rei::say("review", book.journal.size());
        if (h == board && backupError)
            line = L"备份失败。请检查陪伴设置。";
        if (h == board && dirty)
            line = failed ? L"保存失败。稍后再试。" : L"保存中…";
        g.text(line, 22, 71, 228, 13, h == board && (failed || backupError) ? skin::rose : 0x435d81);
        if (h == board && historyOpen) {
            if (reviewing) {
                g.text(L"今天  /  " + journalDay, 18, 151, 372 + x, 17, ink, true, true);
                skin::card(g, 18, 191, 372 + x, 344 + y);
                return;
            }
            if (!searching)
                g.text(journalDay, 116, 152, 176 + x, 17, ink, true, true);
            else
                skin::card(g, 156, 148, 234 + x, 36);
            skin::card(g, 18, 191, 372 + x, 220 + t);
            skin::card(g, 18, 421 + t, 372 + x, 114 + y - t);
            int count = int(SendMessageW(item(Entries), LB_GETCOUNT, 0, 0));
            if (!count) {
                g.text(searching ? L"没有匹配的记录" : L"当天没有记录", 18, 286 + t / 2, 372 + x, 16, muted,
                       true, true);
                g.text(L"速记和待办会按时间保存在这里。", 18, 463 + (t + y) / 2, 372 + x, 13, muted, false,
                       true);
            }
            g.text(to_wstring(count) + L" 条记录", 129, 108, 108, 13, muted, true);
            return;
        }
        if (h == board) {
            W first = L"今天没有定时安排";
            if (!brief.yesterday.empty() && (brief.today.empty() || showing(Reply::Carry)))
                first = L"昨日  " + briefTitle(book.tasks[brief.yesterday.front()]);
            else if (!brief.today.empty())
                first = briefTitle(book.tasks[brief.today.front()]);
            skin::card(g, 18, 144, 372 + x, 146 + t);
            skin::icon(g, Note, 40, 167, skin::cobalt);
            g.text(L"随手记", 57, 156, 69, 15, ink, true);
            g.text(brief.day, 122, 159, 136, 12, muted);
            g.stroke(34, 184.5f, 374 + x, 184.5f, 0xedf1f7);
            g.text(L"待办", 21, 305 + t, 48, 17, ink, true);
            g.box(67, 307 + t, 33, 22, 10, skin::pale);
            g.text(to_wstring(pendingCount()), 67, 309 + t, 33, 12, skin::cobalt, true, true);
            if (brief.streak)
                g.text(L"连续记录 " + to_wstring(brief.streak) + L" 天", 112, 309 + t, 152 + x, 12, muted);
            skin::card(g, 18, 342 + t, 372 + x, 193 + y - t);
            g.box(19, 343 + t, 370 + x, 37, 13, skin::frost);
            g.box(19, 361 + t, 370 + x, 18, 0, skin::frost);
            skin::icon(g, Agenda, 39, 362 + t, skin::cobalt);
            g.text(first, 55, 352 + t, 187 + x, 13, 0x435d81, true);
            if (book.tasks.empty()) {
                g.text(L"还没有待办", 18, 426 + (t + y) / 2, 372 + x, 16, ink, true, true);
                g.text(L"点「新待办」添加事项和提醒时间", 18, 456 + (t + y) / 2, 372 + x, 13, muted, false,
                       true);
            }
        } else if (h == editor) {
            skin::card(g, 18, 144, 372 + x, 188 + y);
            if (taskMode) {
                g.stroke(34, 230 + y, 374 + x, 230 + y, skin::border);
                for (int k = 0; k < 2; ++k) {
                    float cy = 255 + y + k * 44;
                    skin::icon(g, k ? Repeat : Date, 41, cy, skin::cobalt);
                    g.text(k ? L"重复" : L"提醒", 58, cy - 11, 44, 14, ink, true);
                    if (!k && alarmOn)
                        continue;
                    bool focus = GetFocus() == item(Repeat);
                    g.box(104, cy - 17, (k ? 264 : 221) + x, 34, 10, skin::frost, 1,
                          focus ? 0x89aee0 : 0xdceafb);
                    if (!alarmOn)
                        g.text(k ? L"不重复" : L"不提醒", 118, cy - 11, 140, 14, muted);
                }
            } else
                g.text(L"另起一行，追加到便签末尾", 34, 302 + y, 336 + x, 12, muted);
            g.text(L"Ctrl + Enter 保存    /    Esc 取消", 22, 354 + y, 218 + x, 12, muted);
        } else if (ringing >= 0) {
            auto &t = book.tasks[ringing];
            g.text(stamp(t.due).substr(12), 135, 37, 90, 21, skin::rose, true);
            skin::card(g, 18, 108, 372, 63);
            g.box(19, 126, 4, 27, 2, 0xe27889);
        }
    });
    if (h == alert && ringing >= 0) {
        int saved = SaveDC(dc);
        SelectObject(dc, typeface[2]);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(32, 48, 80));
        RECT area{scale(h, 36), scale(h, 115), scale(h, 375), scale(h, 165)};
        RECT measure = area;
        int linesHeight = DrawTextW(dc, book.tasks[ringing].title.c_str(), -1, &measure,
                                    DT_CALCRECT | DT_NOPREFIX | DT_WORDBREAK);
        area.top += max<LONG>(0, (area.bottom - area.top - linesHeight) / 2);
        DrawTextW(dc, book.tasks[ringing].title.c_str(), -1, &area,
                  DT_NOPREFIX | DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS);
        RestoreDC(dc, saved);
    }
}
void draw(const DRAWITEMSTRUCT &d) {
    auto h = GetParent(d.hwndItem);
    if (d.CtlID == List && d.itemID >= book.tasks.size())
        return;
    int n = SaveDC(d.hDC);
    SetViewportOrgEx(d.hDC, d.rcItem.left, d.rcItem.top, nullptr);
    RECT r{0, 0, d.rcItem.right - d.rcItem.left, d.rcItem.bottom - d.rcItem.top};
    glassDC(d.hDC, r, GetDpiForWindow(h), [&](Glass &g) {
        float w = r.right * 96.f / GetDpiForWindow(h), b = r.bottom * 96.f / GetDpiForWindow(h);
        skin::typography(g);
        g.d->Clear(ColorF(skin::white));
        if ((d.CtlID == List || d.CtlID == Entries) && (d.itemState & ODS_SELECTED))
            g.box(0, 1, w, b - 2, 10, 0xe7f2ff);
        if (d.CtlID == Entries) {
            if (d.itemData >= book.journal.size())
                return;
            const auto &e = book.journal[d.itemData];
            unsigned color = e.action == L"提醒"   ? skin::rose
                             : e.action == L"完成" ? skin::teal
                                                   : skin::cobalt;
            g.stroke(65, 0, 65, b, 0xdfe6f6);
            g.dot(65, 16, 5, 5, skin::white);
            g.dot(65, 16, 3.5f, 3.5f, color);
            g.text(e.when.substr(12), 9, 7, 51, 13, muted, true);
            g.text(searching ? e.when.substr(0, 10) + L"  ·  " + e.action : e.action, 82, 5, w - 92, 13,
                   color, true);
            W brief = e.text.substr(0, e.text.find_first_of(L"\r\n"));
            g.text(brief, 82, 24, w - 92, 14, ink);
            return;
        }
        if (d.CtlID == List) {
            const auto &t = book.tasks[d.itemID];
            bool late = !t.done && t.due && t.due <= time(nullptr);
            if (t.done) {
                g.box(11, b / 2 - 9, 18, 18, 5, skin::teal);
                skin::icon(g, Toggle, 20, b / 2, skin::white);
            } else
                g.box(11.5f, b / 2 - 8.5f, 17, 17, 4.5f, 0xf7fbff, 1, late ? skin::rose : 0x779acf);
            W line = t.title;
            replace_if(line.begin(), line.end(), [](wchar_t c) { return c == L'\r' || c == L'\n'; }, L' ');
            g.text(line, 40, 2, w - 52, 15, t.done ? muted : ink, !t.done);
            W status = t.done   ? L"已完成"
                       : !t.due ? L"无提醒"
                                : (late ? L"已到期   " : L"提醒   ") + stamp(t.due);
            if (t.repeat)
                status += L"  ·  " + repeatLabel(t.repeat);
            g.text(status, 40, 24, w - 52, 12.5f, late ? skin::rose : t.done ? skin::teal : muted);
            return;
        }
        if (d.CtlID == Date || (d.CtlID >= schedule::Cancel && d.CtlID <= schedule::Apply))
            schedule::button(g, d, w, b);
        else
            skin::button(g, d, w, b);
    });
    RestoreDC(d.hDC, n);
}
void customRepeat(bool hourly) {
    auto current = parseRepeat(textOf(item(Repeat))).value_or(Recurrence{});
    int count = hourly ? current.hours : current.days;
    W digits = to_wstring(count > 0 ? count : 2);
    W text = L"每 " + digits + (hourly ? L" 小时" : L" 天");
    SetWindowTextW(item(Repeat), text.c_str());
    SetFocus(item(Repeat));
    SendMessageW(item(Repeat), EM_SETSEL, 2, 2 + digits.size());
}
void repeatMenu() {
    auto menu = CreatePopupMenu();
    if (!menu)
        return;
    constexpr Recurrence presets[] = {{}, {.hours = 1}, {.hours = 2}, {.hours = 3}, {.hours = 4},
                                      {.hours = 6}, {.hours = 12}, {1}, {7}, {-1}, {2}, {14}, {30}};
    constexpr int customHours = size(presets) + 1, customDays = customHours + 1;
    auto current = parseRepeat(textOf(item(Repeat)));
    auto append = [&](int id, const W &label, bool checked) {
        AppendMenuW(menu, MF_STRING | (checked ? MF_CHECKED : 0), id, label.c_str());
    };
    bool matched = false;
    for (int i = 0; i < int(size(presets)); ++i) {
        auto rule = presets[i];
        if (i && presets[i - 1].hours && !rule.hours) {
            append(customHours, L"自定义小时数…", !matched && current && current->hours);
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        }
        append(i + 1, repeatLabel(rule), current == rule);
        matched |= current == rule;
        if (!rule)
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    append(customDays, L"自定义天数…", !matched && current && current->days > 0);
    RECT r{};
    GetWindowRect(item(Choices), &r);
    int n = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTALIGN, r.right, r.bottom, 0, editor, nullptr);
    DestroyMenu(menu);
    if (n == customHours || n == customDays)
        customRepeat(n == customHours);
    else if (n > 0 && n < customHours)
        SetWindowTextW(item(Repeat), repeatLabel(presets[n - 1]).c_str());
}
void command(int id, int event) {
    if (id >= schedule::Cancel && id <= schedule::Apply) {
        schedule::command(id, event);
        return;
    }
    switch (id) {
    case Date:
        if (taskMode && alarmOn && !schedule::open)
            schedule::show(true);
        break;
    case Talk:
        talk(0);
        break;
    case Agenda:
        showAgenda();
        break;
    case Timeline:
        if (historyOpen)
            welcome(time(nullptr));
        setPage(!historyOpen);
        animate(board);
        break;
    case Alarm:
        alarmOn = !alarmOn;
        syncAlarm();
        animate(editor);
        break;
    case Choices:
        repeatMenu();
        break;
    case Repeat:
        if (event == EN_SETFOCUS || event == EN_KILLFOCUS)
            InvalidateRect(editor, nullptr, FALSE);
        break;
    case Archive:
        if (searching)
            setPage(true);
        else
            openSearch();
        break;
    case Month:
    case Query:
        if (searching && (event == CBN_SELCHANGE || event == EN_CHANGE))
            loadDay(journalDay);
        break;
    case Today:
        setPage(true);
        break;
    case PreviousDay:
    case NextDay: {
        W day = adjacentDay(book, journalDay, id == PreviousDay ? -1 : 1, dayOf(time(nullptr)));
        if (!day.empty())
            loadDay(day);
        break;
    }
    case ExportDay:
        if (searching)
            openResult();
        else
            exportJournal(board, book, journalDay, reviewing ? textOf(item(Body)) : W{});
        break;
    case Entries:
        if (searching && event == LBN_DBLCLK)
            openResult();
        else if (event == LBN_SELCHANGE)
            entryDetail();
        break;
    case Note:
        if (!changing && event == EN_CHANGE) {
            book.note = textOf(item(Note));
            record(book, L"便签快照", book.note);
            changed();
        }
        break;
    case List:
        if (event == LBN_SELCHANGE)
            actions();
        if (event == LBN_DBLCLK && selection() >= 0)
            compose(true, selection());
        break;
    case Pin:
        book.top = !book.top;
        SetWindowPos(board, book.top ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        SetWindowTextW(item(Pin), book.top ? L"取消置顶" : L"置顶");
        changed();
        break;
    case Quick:
        quickNote();
        break;
    case Add:
        compose(true);
        break;
    case Edit:
        if (selection() >= 0)
            compose(true, selection());
        break;
    case Mode:
        setMode(!taskMode);
        animate(editor);
        SetFocus(item(Input));
        break;
    case Submit:
        submit();
        break;
    case ViewTask:
        if (ringing >= 0) {
            if (IsWindowVisible(editor) && editing != ringing && (editing >= 0 || hasDraft())) {
                W title = book.tasks[ringing].title;
                MessageBoxW(alert, title.c_str(), L"零语 Memo · 待办详情", MB_OK);
                break;
            }
            SendMessageW(item(List), LB_SETCURSEL, ringing, 0);
            actions();
            compose(true, ringing);
        }
        break;
    case Toggle:
    case Remove:
    case Later:
    case Ack:
    case Finish:
        changeTask(id);
        break;
    }
}
LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SHOWWINDOW:
        if (w)
            PostMessageW(h, WM_APP + 72, 0, 0);
        else {
            KillTimer(h, motionTimer);
            surfaceOf(h).began = 0;
        }
        if (h == editor || h == alert)
            redrawFaces();
        break;
    case WM_APP + 72:
        animate(h);
        return 0;
    case WM_LBUTTONDOWN: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        int z = zone(h, dip(h, p.x), dip(h, p.y));
        if (z) {
            ClientToScreen(h, &p);
            beginDrag(h, z, p);
            return 0;
        }
        break;
    }
    case WM_MOUSEMOVE:
        if (drag.window == h) {
            POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ClientToScreen(h, &p);
            dragTo(p);
            return 0;
        }
        break;
    case WM_LBUTTONUP:
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
        endDrag(h, m == WM_LBUTTONUP);
        break;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT && HWND(w) == h) {
            POINT p{};
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            int z = zone(h, dip(h, p.x), dip(h, p.y));
            if (z) {
                auto c = z == Strip                                   ? IDC_HAND
                         : z == Divider || z == Top || z == Bottom    ? IDC_SIZENS
                         : z == Left || z == Right                    ? IDC_SIZEWE
                         : z == (Left | Top) || z == (Right | Bottom) ? IDC_SIZENWSE
                                                                      : IDC_SIZENESW;
                SetCursor(LoadCursorW(nullptr, c));
                return TRUE;
            }
        }
        break;
    case WM_SYSCOMMAND:
        if ((w & 0xfff0) == SC_MINIMIZE && h != alert) {
            fold(h, true);
            return 0;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        paint(h, BeginPaint(h, &ps));
        EndPaint(h, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        paint(h, HDC(w));
        return 0;
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        SetTextColor(HDC(w), RGB(32, 57, 86));
        if (h == editor && (HWND(l) == item(Repeat) || HWND(l) == item(schedule::Hour) ||
                            HWND(l) == item(schedule::Minute))) {
            SetBkColor(HDC(w), RGB(234, 244, 255));
            SetDCBrushColor(HDC(w), RGB(234, 244, 255));
            return LRESULT(GetStockObject(DC_BRUSH));
        }
        SetBkColor(HDC(w), RGB(255, 255, 255));
        return LRESULT(GetStockObject(WHITE_BRUSH));
    case WM_DRAWITEM:
        draw(*(DRAWITEMSTRUCT *)l);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(w) == Fold && HIWORD(w) == BN_CLICKED)
            fold(h, true);
        else if (LOWORD(w) == Hide || LOWORD(w) == IDCANCEL)
            SendMessageW(h, WM_CLOSE, 0, 0);
        else
            command(LOWORD(w), HIWORD(w));
        return 0;
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(h, &p);
        if (zone(h, dip(h, p.x), dip(h, p.y)))
            return HTCLIENT;
        if (p.y < scale(h, h == alert ? 103 : 142) && ChildWindowFromPoint(h, p) == h)
            return HTCAPTION;
        break;
    }
    case WM_DPICHANGED: {
        auto r = (RECT *)l;
        layout(h);
        position(h, {r->left, r->top});
        return 0;
    }
    case WM_EXITSIZEMOVE:
        if (h == board) {
            RECT r{};
            GetWindowRect(h, &r);
            book.x = r.left;
            book.y = r.top;
            changed();
        }
        return 0;
    case WM_TIMER:
        if (w == motionTimer) {
            if (motion(h) >= 1 || !motionAllowed() || !IsWindowVisible(h)) {
                KillTimer(h, motionTimer);
                surfaceOf(h).began = 0;
            }
            RECT band{0, 0, scale(h, extent(h).w), scale(h, compact(h) ? 38 : 142)};
            InvalidateRect(h, &band, FALSE);
            return 0;
        }
        if (w == saveTimer)
            flush();
        if (w == clockTimer) {
            auto now = time(nullptr);
            auto today = dayOf(now);
            static WORD lastHour = 24;
            auto hour = localTime(now).wHour;
            if (lastHour != hour) {
                lastHour = hour;
                InvalidateRect(board, nullptr, FALSE);
                InvalidateRect(bar, nullptr, FALSE);
            }
            if (schedule::open && today != todayKey)
                schedule::calendar();
            else if (schedule::open && IsWindowEnabled(item(schedule::Apply)) && schedule::candidate() <= now)
                schedule::refresh();
            if (today != todayKey) {
                InvalidateRect(item(Date), nullptr, FALSE);
                if (historyOpen)
                    loadDay(journalDay == todayKey ? today : journalDay);
                todayKey = today;
                backupAll = true;
                syncBrief(now);
                InvalidateRect(item(List), nullptr, FALSE);
            }
            if (responseUntil && GetTickCount64() >= responseUntil) {
                responseUntil = 0;
                redrawFaces();
            }
            checkDue();
            routineTick(now);
        }
        return 0;
    case WM_QUERYENDSESSION:
        return h != board || checkpoint();
    case WM_CLOSE:
        if (h == editor)
            closeEditor();
        else if (h == alert)
            changeTask(Ack);
        else if (flush())
            ShowWindow(board, SW_HIDE);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
bool key(MSG &msg) {
    if (!owns(msg.hwnd) || msg.message != WM_KEYDOWN)
        return false;
    auto root = GetAncestor(msg.hwnd, GA_ROOT);
    bool ctrl = GetKeyState(VK_CONTROL) < 0;
    if ((root == board || root == editor) && ctrl && msg.wParam == 'M') {
        fold(root, !compact(root));
        return true;
    }
    if ((root == board || root == editor) && compact(root)) {
        if (msg.wParam == VK_RETURN || msg.wParam == VK_SPACE)
            fold(root, false);
        else if (msg.wParam == VK_ESCAPE)
            SendMessageW(root, WM_CLOSE, 0, 0);
        return true;
    }
    if (root == editor && schedule::open)
        return schedule::key(msg);
    if (msg.hwnd == item(Date) && (msg.wParam == VK_F4 || msg.wParam == VK_DOWN || msg.wParam == VK_RETURN)) {
        schedule::show(true);
        return true;
    }
    if (msg.hwnd == item(Repeat) && (msg.wParam == VK_F4 || msg.wParam == VK_DOWN)) {
        repeatMenu();
        return true;
    }
    if (ctrl && msg.wParam == 'F' && root == board)
        openSearch();
    else if (msg.wParam == VK_ESCAPE && SendMessageW(item(Month), CB_GETDROPPEDSTATE, 0, 0))
        return false;
    else if (searching && msg.wParam == VK_RETURN && (msg.hwnd == item(Entries) || msg.hwnd == item(Query)))
        openResult();
    else if (ctrl && msg.wParam == 'A' &&
             (msg.hwnd == item(Note) || msg.hwnd == item(Input) || msg.hwnd == item(Body) ||
              msg.hwnd == item(Query) || msg.hwnd == item(Repeat)))
        SendMessageW(msg.hwnd, EM_SETSEL, 0, -1);
    else if (ctrl && msg.wParam == VK_RETURN && root == editor)
        submit();
    else if (msg.wParam == VK_ESCAPE)
        SendMessageW(root, WM_CLOSE, 0, 0);
    else if (msg.wParam == VK_TAB)
        return IsDialogMessageW(root, &msg);
    else if (msg.hwnd == item(List) && msg.wParam == VK_SPACE)
        changeTask(Toggle);
    else if (msg.hwnd == item(List) && msg.wParam == VK_RETURN && selection() >= 0)
        compose(true, selection());
    else
        return false;
    return true;
}
bool createWindows() {
    INITCOMMONCONTROLSEX init{sizeof init, ICC_DATE_CLASSES};
    if (!InitCommonControlsEx(&init))
        return false;
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"REIsaid.Memo";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpfnWndProc = proc;
    if (!RegisterClassW(&wc))
        return false;
    auto make = [&](const wchar_t *name) {
        return CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, name, WS_POPUP | WS_CLIPCHILDREN, 0, 0, 1,
                               1, nullptr, nullptr, wc.hInstance, nullptr);
    };
    board = make(L"零语 Memo · 桌面便签");
    editor = make(L"零语 Memo · 速记与待办");
    alert = make(L"零语 Memo · 到点提醒");
    if (!board || !editor || !alert || !createBubble())
        return false;
    bool ok = true;
    auto add = [&](HWND h, int id, const wchar_t *title, const wchar_t *cls = L"BUTTON",
                   DWORD style = BS_OWNERDRAW) {
        HWND child = CreateWindowExW(0, cls, title, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 1, 1, h,
                                     HMENU(INT_PTR(id)), wc.hInstance, nullptr);
        if (!child)
            ok = false;
        else if (wcscmp(cls, L"BUTTON") == 0)
            SetWindowSubclass(child, skin::track, 1, 0);
    };
    DWORD multi = ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL;
    add(board, Note, L"", L"EDIT", multi);
    add(board, Pin, book.top ? L"取消置顶" : L"置顶");
    add(board, Fold, L"收起便签");
    add(board, Hide, L"×");
    add(board, Quick, L"速记");
    add(board, Add, L"＋ 待办");
    add(board, List, L"", L"LISTBOX",
        LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT | WS_VSCROLL);
    add(board, Toggle, L"标为完成");
    add(board, Edit, L"编辑");
    add(board, Remove, L"删除");
    add(board, Timeline, L"时间线");
    add(board, Talk, L"说句话");
    add(board, Agenda, L"今日安排");
    add(board, Archive, L"搜档案");
    add(board, Query, L"", L"EDIT", ES_AUTOHSCROLL);
    SendMessageW(item(Query), EM_SETCUEBANNER, TRUE, LPARAM(L"搜索文字、日期或对白"));
    add(board, Month, L"", L"COMBOBOX", CBS_DROPDOWNLIST | WS_VSCROLL);
    add(board, PreviousDay, L"‹ 上一天");
    add(board, NextDay, L"下一天 ›");
    add(board, Today, L"回到今天");
    add(board, Entries, L"", L"LISTBOX",
        LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT | WS_VSCROLL);
    add(board, Body, L"", L"EDIT", multi | ES_READONLY);
    add(board, ExportDay, L"导出当日 MD");
    add(editor, Input, L"", L"EDIT", multi);
    add(editor, Mode, L"改为待办");
    add(editor, Hide, L"×");
    add(editor, Fold, L"收起为悬浮条");
    add(editor, Alarm, L"关闭提醒");
    add(editor, Date, L"选择提醒时间");
    add(editor, Repeat, L"", L"EDIT", ES_AUTOHSCROLL);
    add(editor, Choices, L"选择重复周期");
    SendMessageW(item(Repeat), EM_SETLIMITTEXT, 12, 0);
    add(editor, Submit, L"追加到便签");
    schedule::create(add);
    add(alert, Later, L"10 分钟后提醒");
    add(alert, ViewTask, L"查看");
    add(alert, Ack, L"知道了");
    add(alert, Finish, L"完成");
    if (!ok)
        return false;
    SetWindowSubclass(item(List), skin::checks, 1, 0);
    for (auto id : {Note, Body, Input})
        SetWindowSubclass(item(id), skin::scrollWhenNeeded, 1, 0);
    SendMessageW(item(Note), EM_SETLIMITTEXT, 0, 0);
    SendMessageW(item(Input), EM_SETLIMITTEXT, 0, 0);
    changing = true;
    SetWindowTextW(item(Note), book.note.c_str());
    changing = false;
    for (auto h : {board, editor, alert})
        layout(h);
    refresh(0);
    syncBrief(time(nullptr));
    todayKey = brief.day;
    setPage(false);
    return true;
}
bool start(bool login = false) {
    try {
        book = readBook();
    } catch (...) {
        MessageBoxW(
            nullptr,
            (L"便签读取失败，已保留原文件。请检查或备份后修复：\n" + (home / L"memo.json").wstring()).c_str(),
            L"零语 Memo", MB_ICONERROR);
        return false;
    }
    if (!createWindows() || !SetTimer(board, clockTimer, 2000, nullptr)) {
        MessageBoxW(nullptr, L"无法创建便签或启动提醒。", L"零语 Memo", MB_ICONERROR);
        return false;
    }
    position(board, {book.x, book.y});
    if (GetFileAttributesW((home / L"memo.json").c_str()) != INVALID_FILE_ATTRIBUTES)
        queueBackup();
    if (book.top && !login)
        ShowWindow(board, SW_SHOWNOACTIVATE);
    if (auto &recovery = book.recovery) {
        compose(recovery->task, recovery->index, &*recovery);
    }
    return true;
}
} // namespace memo
