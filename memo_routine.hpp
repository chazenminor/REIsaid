#pragma once
#include "memo_companion.hpp"
#include "memo_journal.hpp"

namespace memo {
optional<Recurrence> parseRepeat(W value) {
    value = trim(value);
    if (value == L"不重复")
        return Recurrence{};
    if (value == L"每天")
        return Recurrence{1};
    if (value == L"每周")
        return Recurrence{7};
    if (value == L"工作日")
        return Recurrence{-1};
    if (value == L"每小时" || value == L"每个小时")
        return Recurrence{.hours = 1};
    bool hourly = value.ends_with(L"小时") || value.ends_with(L"h") || value.ends_with(L"H");
    if (hourly || value.ends_with(L"天")) {
        value = trim(value.substr(0, value.size() - (value.ends_with(L"小时") ? 2 : 1)));
        if (hourly && value.ends_with(L"个"))
            value = trim(value.substr(0, value.size() - 1));
        if (value.starts_with(L"每"))
            value = trim(value.substr(value.starts_with(L"每隔") ? 2 : 1));
    }
    if (value.empty() || value.size() > 3 || value.find_first_not_of(L"0123456789") != W::npos)
        return nullopt;
    int n = _wtoi(value.c_str());
    Recurrence rule = hourly ? Recurrence{.hours = n} : Recurrence{n};
    if (!n || !rule.valid())
        return nullopt;
    return rule;
}
// Skip missed periods. Calendar rules keep local wall time, hourly rules count elapsed seconds.
time_t nextOccurrence(const Task &task, time_t now) {
    using namespace std::chrono;
    if (!task.repeat || !task.due)
        return 0;
    time_t anchor = task.scheduled ? task.scheduled : task.due;
    if (task.repeat.hours) {
        // Advance from the scheduled instant even after snoozing or missing multiple periods.
        time_t interval = time_t(task.repeat.hours) * 3600;
        time_t periods = now < anchor ? 1 : (now - anchor) / interval + 1;
        auto candidate = anchor + periods * interval;
        return localTime(candidate).wYear ? candidate : 0;
    }
    auto base = localTime(anchor);
    auto civil = [](SYSTEMTIME d) -> sys_days { return year(d.wYear) / month(d.wMonth) / day(d.wDay); };
    auto date = civil(base);
    auto step = days{max(1, task.repeat.days)};
    auto elapsed = civil(localTime(now)) - date;
    date += step * max<days::rep>(1, elapsed / step);
    for (int i = 0; i < 8; ++i, date += step) {
        if (task.repeat.days == -1 && weekday(date).iso_encoding() > 5)
            continue;
        auto ymd = year_month_day(date);
        base.wYear = WORD(int(ymd.year()));
        base.wMonth = WORD(unsigned(ymd.month()));
        base.wDay = WORD(unsigned(ymd.day()));
        auto candidate = minute(base);
        if (candidate > now)
            return candidate;
    }
    return 0;
}
bool advanceOccurrence(Book &b, int index, bool skipped, time_t now) {
    auto &t = b.tasks[index];
    time_t due = nextOccurrence(t, now);
    if (!due)
        return false;
    W text = taskText(t) + L"\r\n下一次    " + stamp(due);
    t.scheduled = t.due = due;
    t.done = t.announced = t.acknowledged = false;
    record(b, skipped ? L"跳过" : L"完成", text, skipped ? "skip" : "repeat", now);
    return true;
}
W focusLabel(const Book &b, time_t now) {
    if (b.focusReady)
        return L"专注结束 · 休息一下";
    if (!b.focusUntil)
        return L"开始专注 · 25 分钟";
    auto left = max<time_t>(0, b.focusUntil - now);
    wchar_t s[48]{};
    swprintf_s(s, L"专注中  %02lld:%02lld", (long long)(left / 60), (long long)(left % 60));
    return s;
}
bool finishFocus(Book &b, time_t now) {
    if (!b.focusUntil || b.focusUntil > now)
        return false;
    auto end = b.focusUntil;
    b.focusUntil = 0;
    b.focusReady = true;
    record(b, L"专注结束", L"25 分钟 · 计时到点 " + stamp(end), "rest", now);
    return true;
}
struct Review {
    int finished = 0, notes = 0, sessions = 0, open = 0;
    W text;
    W summary() const {
        return L"完成 " + to_wstring(finished) + L"  ·  速记 " + to_wstring(notes) + L"  ·  未完 " +
               to_wstring(open);
    }
};
Review reviewOf(const Book &b, const W &today) {
    Review result;
    W done, notes, pending;
    for (const auto &entry : b.journal) {
        if (!entry.when.starts_with(today))
            continue;
        if (entry.action == L"完成") {
            ++result.finished;
            done += entry.when.substr(12) + L"  " + entry.text + L"\r\n";
        } else if (entry.action == L"速记") {
            ++result.notes;
            notes += entry.when.substr(12) + L"  " + entry.text + L"\r\n";
        } else if (entry.action == L"专注结束")
            ++result.sessions;
    }
    for (auto &t : b.tasks) {
        if (t.done || (t.due && dayOf(t.due) > today))
            continue;
        ++result.open;
        pending += L"· " + t.title + (t.due ? L"  (" + stamp(t.due) + L")" : L"  (未定时)") + L"\r\n";
    }
    auto section = [](W label, const W &value) {
        return L"\r\n" + label + L"\r\n" + (value.empty() ? L"—\r\n" : value);
    };
    result.text = result.summary() + L"\r\n专注到点 " + to_wstring(result.sessions) + L" 次\r\n" +
                  section(L"01   已完成", done) + section(L"02   今日速记", notes) +
                  section(L"03   截至今天未完 · 含未定时", pending);
    return result;
}
bool reviewDue(const Book &b, time_t now) {
    auto t = localTime(now);
    return b.eveningReview && b.bubbles && t.wHour == 21 && t.wMinute >= 30 && b.reviewDay != dayOf(now);
}
bool matchesEntry(const Entry &e, const W &month, const W &query) {
    if (!e.when.starts_with(month))
        return false;
    if (query.empty())
        return true;
    auto contains = [&](const W &s) {
        return !s.empty() && FindNLSStringEx(LOCALE_NAME_USER_DEFAULT, FIND_FROMSTART | NORM_IGNORECASE,
                                             s.data(), int(s.size()), query.data(), int(query.size()),
                                             nullptr, nullptr, nullptr, 0) >= 0;
    };
    return contains(e.when) || contains(e.action) || contains(e.text) || contains(e.reply);
}
fs::path backupDir() {
    return home / L"backups";
}
// Source stays authoritative. Keep seven weekday slots, never copy translation settings or overwrite
// memo.json.
bool backupBook(const Book &b, time_t now, bool allMonths) {
    try {
        auto dir = backupDir();
        fs::create_directories(dir / L"months");
        auto temp = dir / L"snapshot.tmp";
        auto slot = dir / (L"memo-" + to_wstring(localTime(now).wDayOfWeek) + L".json");
        if (!CopyFileW((home / L"memo.json").c_str(), temp.c_str(), FALSE) ||
            !MoveFileExW(temp.c_str(), slot.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return false;
        set<W> months;
        for (auto &e : b.journal) {
            auto month = e.when.substr(0, 7);
            if (month.size() != 7 || month[4] != L'-' || month.find_first_not_of(L"0123456789-") != W::npos)
                return false;
            if (allMonths || month == b.journal.back().when.substr(0, 7))
                months.insert(month);
        }
        for (const auto &month : months) {
            auto target = dir / L"months" / (month + L".md");
            if (!notes::writeNote(target, journalMarkdown(b, month)))
                return false;
        }
        return true;
    } catch (...) {
        return false;
    }
}
// Only changed by an explicit click in the companion menu; no elevated privileges required.
fs::path startupShortcut() {
    wchar_t path[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_STARTUP, nullptr, 0, path)))
        return {};
    return fs::path(path) / L"REIsaid Memo.lnk";
}
bool startupEnabled() {
    auto link = startupShortcut();
    return !link.empty() && GetFileAttributesW(link.c_str()) != INVALID_FILE_ATTRIBUTES;
}
bool createShortcut(const fs::path &path) {
    wchar_t exe[32768]{};
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    if (!GetModuleFileNameW(nullptr, exe, size(exe)) || path.empty())
        return false;
    return SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) &&
           SUCCEEDED(link->SetPath(exe)) && SUCCEEDED(link->SetArguments(L"--startup")) &&
           SUCCEEDED(link->SetWorkingDirectory(fs::path(exe).parent_path().c_str())) &&
           SUCCEEDED(link.As(&file)) && SUCCEEDED(file->Save(path.c_str(), TRUE));
}
} // namespace memo
