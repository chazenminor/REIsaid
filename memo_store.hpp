#pragma once
#include "core.hpp"
#include "rei_voice.hpp"
#include <ctime>
#include <optional>

namespace memo {
struct Recurrence {
    int days{};  // -1 for weekdays, 1..365 for calendar days.
    int hours{}; // Fixed elapsed hours, independent of local calendar changes.
    bool operator==(const Recurrence &) const = default;
    explicit operator bool() const {
        return days || hours;
    }
    bool valid() const {
        return hours ? !days && hours > 0 && hours <= 999 : days >= -1 && days <= 365;
    }
};
struct Task {
    W title;
    time_t due = 0;
    bool done = false, acknowledged = false;
    // Stable across Book copies while a modal dialog runs a nested message loop.
    inline static uint64_t serial = 0;
    uint64_t id = ++serial;
    bool announced = false;
    W createdDay{};       // Unknown on older tasks; don't infer it from potentially duplicate titles.
    Recurrence repeat{};
    time_t scheduled = 0; // Original occurrence, unchanged by snooze.
};
struct Draft {
    W text;
    bool task;
    int index;
    time_t due;
    W repeatText{};
};
struct Entry {
    W when, action, text, reply;
};
// Expanded sizes are device-independent. A strip never overwrites these preferences.
struct WindowSize {
    int w, h;
};
struct Book {
    WindowSize panel{408, 600}, composer{408, 398};
    int noteShare = 390, historyShare = 632; // thousandths of the available area
    W note;
    vector<Task> tasks;
    optional<Draft> recovery;
    vector<Entry> journal;
    W morningDay;
    time_t lastActive = 0, focusUntil = 0;
    W reviewDay;
    bool focusReady = false, bubbles = true, eveningReview = true, autoBackup = true;
    bool checkUpdates = false;
    bool top = false;
    int x = CW_USEDEFAULT, y = CW_USEDEFAULT;

    int nextDue(time_t now) const {
        int first = -1;
        for (int i = 0; i < int(tasks.size()); ++i) {
            const auto &t = tasks[i];
            if (!t.done && !t.acknowledged && t.due && t.due <= now &&
                (first < 0 || t.due < tasks[first].due))
                first = i;
        }
        return first;
    }
    void append(const W &text) {
        if (!note.empty() && note.back() != L'\n')
            note += L"\r\n";
        note += text;
    }
};

SYSTEMTIME localTime(time_t value) {
    tm t{};
    if (localtime_s(&t, &value))
        return {};
    return {WORD(t.tm_year + 1900), WORD(t.tm_mon + 1), WORD(t.tm_wday), WORD(t.tm_mday),
            WORD(t.tm_hour),        WORD(t.tm_min),     WORD(t.tm_sec),  0};
}
time_t minute(SYSTEMTIME d) {
    tm t{};
    t.tm_year = d.wYear - 1900;
    t.tm_mon = d.wMonth - 1;
    t.tm_mday = d.wDay;
    t.tm_hour = d.wHour;
    t.tm_min = d.wMinute;
    t.tm_isdst = -1;
    auto value = mktime(&t);
    // Reject normalized dates, including a skipped hour at a DST change.
    if (value < 0 || t.tm_year + 1900 != d.wYear || t.tm_mon + 1 != d.wMonth || t.tm_mday != d.wDay ||
        t.tm_hour != d.wHour || t.tm_min != d.wMinute)
        return -1;
    return value;
}
W stamp(time_t value) {
    auto d = localTime(value);
    wchar_t buf[32]{};
    swprintf_s(buf, L"%04d-%02d-%02d  %02d:%02d", d.wYear, d.wMonth, d.wDay, d.wHour, d.wMinute);
    return buf;
}
W dayOf(time_t t) {
    return stamp(t).substr(0, 10);
}
bool passive(const W &action) {
    return action == L"提醒" || action == L"专注结束";
}
W repeatLabel(Recurrence rule) {
    if (rule.hours)
        return rule.hours == 1 ? L"每小时" : L"每 " + to_wstring(rule.hours) + L" 小时";
    int days = rule.days;
    if (days == -1)
        return L"工作日";
    if (days == 1)
        return L"每天";
    if (days == 7)
        return L"每周";
    return days ? L"每 " + to_wstring(days) + L" 天" : L"不重复";
}
void record(Book &b, const W &action, const W &text, const string &scene = {}, time_t at = time(nullptr)) {
    W when = stamp(at);
    if (!passive(action))
        b.lastActive = at;
    // Repeated typing updates the day's one manual snapshot, never a log of keystrokes.
    if (action == L"便签快照") {
        auto day = when.substr(0, 10);
        auto old = find_if(b.journal.rbegin(), b.journal.rend(),
                           [&](auto &e) { return e.action == action && e.when.starts_with(day); });
        if (old != b.journal.rend())
            b.journal.erase(next(old).base());
    }
    b.journal.push_back({when, action, text, scene.empty() ? W{} : rei::say(scene, b.journal.size())});
}
W taskText(const Task &t) {
    return t.title + (t.due ? L"\r\n提醒时间  " + stamp(t.due) : W{}) +
           (t.repeat ? L"  ·  " + repeatLabel(t.repeat) : W{});
}
Book readBook() {
    auto path = home / L"memo.json";
    Book b;
    if (!fs::exists(path))
        return b;
    ifstream f(path, ios::binary);
    auto j = J::parse(f);
    auto &version = j.at("version");
    if (!version.is_number_integer() || version < 1 || version > 4 || !j.at("tasks").is_array())
        throw runtime_error("memo format");
    b.note = wide(j.at("note"));
    b.morningDay = wide(j.value("morningDay", string{}));
    b.lastActive = j.value("lastActive", time_t{});
    if (b.lastActive < 0 || (b.lastActive && !localTime(b.lastActive).wYear))
        throw runtime_error("memo activity");
    b.focusUntil = j.value("focusUntil", time_t{});
    b.focusReady = j.value("focusReady", false);
    b.reviewDay = wide(j.value("reviewDay", string{}));
    b.bubbles = j.value("bubbles", true);
    b.eveningReview = j.value("eveningReview", true);
    b.autoBackup = j.value("autoBackup", true);
    if (b.focusUntil < 0 || (b.focusUntil && (!localTime(b.focusUntil).wYear || b.focusReady)))
        throw runtime_error("focus timer");
    b.checkUpdates = j.contains("checkUpdates") && j["checkUpdates"] == true;
    b.top = j.at("top");
    b.x = j.at("x");
    b.y = j.at("y");
    auto dim = [&](const char *key, int fallback, int low, int high) {
        return j.contains(key) && j[key].is_number_integer() ? clamp(j[key].get<int>(), low, high) : fallback;
    };
    b.panel = {dim("panelWidth", 408, 376, 8192), dim("panelHeight", 600, 480, 8192)};
    b.composer = {dim("composerWidth", 408, 376, 8192), dim("composerHeight", 398, 374, 8192)};
    b.noteShare = dim("noteShare", 390, 0, 1000);
    b.historyShare = dim("historyShare", 632, 0, 1000);
    for (auto &r : j.at("tasks")) {
        Task task{wide(r.at("title")), r.at("due").get<time_t>(), r.at("done").get<bool>(),
                  r.at("acknowledged").get<bool>()};
        if (task.title.empty() || task.due < 0 || (task.due && !localTime(task.due).wYear))
            throw runtime_error("memo task");
        task.announced = r.value("announced", false);
        task.createdDay = wide(r.value("createdDay", string{}));
        if (r.contains("repeat")) {
            const auto &days = r.at("repeat");
            if (!days.is_number_integer() || days < -1 || days > 365)
                throw runtime_error("memo day recurrence");
            task.repeat.days = days.get<int>();
        }
        if (r.contains("repeatHours")) {
            const auto &hours = r.at("repeatHours");
            if (version != 4 || !hours.is_number_integer() || hours < 1 || hours > 999)
                throw runtime_error("memo hourly recurrence");
            task.repeat.hours = hours.get<int>();
        }
        task.scheduled = r.value("scheduled", task.due);
        if (!task.repeat.valid() ||
            (task.repeat && (!task.due || task.scheduled <= 0 || !localTime(task.scheduled).wYear)))
            throw runtime_error("memo recurrence");
        b.tasks.push_back(std::move(task));
    }
    if (j.at("version") != 1) {
        if (!j.at("journal").is_array())
            throw runtime_error("memo journal");
        for (const auto &row : j.at("journal")) {
            Entry e{wide(row.at("when")), wide(row.at("action")), wide(row.at("text")),
                    wide(row.at("reply"))};
            if (e.when.size() != 17 || e.when.find_first_not_of(L"0123456789- :") != W::npos ||
                e.action.empty())
                throw runtime_error("memo entry");
            b.journal.push_back(std::move(e));
        }
    }
    if (j.contains("draft")) {
        const auto &d = j.at("draft");
        Draft draft{wide(d.at("text")), d.at("task").get<bool>(), d.at("index").get<int>(),
                    d.at("due").get<time_t>()};
        if (draft.index < -1 || draft.index >= int(b.tasks.size()) || (draft.index >= 0 && !draft.task) ||
            draft.due < 0 || (draft.due && !localTime(draft.due).wYear))
            throw runtime_error("memo draft");
        draft.repeatText = wide(d.value("repeatText", string{}));
        b.recovery = std::move(draft);
    }
    return b;
}
bool writeBook(const Book &b) {
    try {
        J j = {{"version", 3},
               {"focusUntil", b.focusUntil},
               {"focusReady", b.focusReady},
               {"reviewDay", utf(b.reviewDay)},
               {"bubbles", b.bubbles},
               {"eveningReview", b.eveningReview},
               {"autoBackup", b.autoBackup},
               {"note", utf(b.note)},
               {"checkUpdates", b.checkUpdates},
               {"top", b.top},
               {"panelWidth", b.panel.w},
               {"panelHeight", b.panel.h},
               {"composerWidth", b.composer.w},
               {"composerHeight", b.composer.h},
               {"noteShare", b.noteShare},
               {"historyShare", b.historyShare},
               {"x", b.x},
               {"morningDay", utf(b.morningDay)},
               {"lastActive", b.lastActive},
               {"y", b.y},
               {"tasks", J::array()},
               {"journal", J::array()}};
        for (const auto &e : b.journal)
            j["journal"].push_back({{"when", utf(e.when)},
                                    {"action", utf(e.action)},
                                    {"text", utf(e.text)},
                                    {"reply", utf(e.reply)}});
        for (auto &t : b.tasks) {
            if (!t.repeat.valid() || (t.repeat && t.due <= 0))
                return false;
            j["tasks"].push_back({{"title", utf(t.title)},
                                  {"due", t.due},
                                  {"done", t.done},
                                  {"repeat", t.repeat.days},
                                  {"scheduled", t.scheduled ? t.scheduled : t.due},
                                  {"createdDay", utf(t.createdDay)},
                                  {"announced", t.announced},
                                  {"acknowledged", t.acknowledged}});
            if (t.repeat.hours) {
                // Keep v3 for day-only books. Older readers must not discard an hourly rule on save.
                j["version"] = 4;
                j["tasks"].back()["repeatHours"] = t.repeat.hours;
            }
        }
        if (auto &draft = b.recovery)
            j["draft"] = {{"text", utf(draft->text)},
                          {"task", draft->task},
                          {"repeatText", utf(draft->repeatText)},
                          {"index", draft->index},
                          {"due", draft->due}};
        fs::create_directories(home);
        auto tmp = home / L"memo.tmp";
        ofstream f(tmp, ios::binary);
        f << j.dump(2);
        f.close();
        return f && MoveFileExW(tmp.c_str(), (home / L"memo.json").c_str(),
                                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    } catch (...) {
        return false;
    }
}
} // namespace memo
