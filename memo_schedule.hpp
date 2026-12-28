#pragma once

// The picker edits a private wall-clock value. Only Apply changes the composer.
namespace memo::schedule {
using namespace std::chrono;
enum Control {
    Cancel = 400,
    Ten,
    Half,
    HourLater,
    Tomorrow,
    Previous,
    Next,
    Now,
    FirstDay,
    LastDay = FirstDay + 41,
    HourUp,
    MinuteUp,
    Hour,
    Minute,
    HourDown,
    MinuteDown,
    Quarter,
    LastQuarter = Quarter + 3,
    Apply
};
bool open{};
time_t due{};
sys_days selected, first;
HFONT numbers{};
int numberDpi{};
bool filling{};

sys_days civil(time_t value) {
    auto d = localTime(value);
    return year(d.wYear) / month(d.wMonth) / day(d.wDay);
}
time_t at(sys_days date, int h, int m) {
    auto d = year_month_day(date);
    return minute(
        {WORD(int(d.year())), WORD(unsigned(d.month())), 0, WORD(unsigned(d.day())), WORD(h), WORD(m), 0, 0});
}
W two(int n) {
    return (n < 10 ? L"0" : L"") + to_wstring(n);
}
W dateLabel(time_t value, time_t now) {
    auto d = localTime(value);
    auto diff = (civil(value) - civil(now)).count();
    if (diff >= 0 && diff <= 2)
        return W(diff == 0   ? L"今天"
                 : diff == 1 ? L"明天"
                             : L"后天") +
               L"  周" + L"日一二三四五六"[d.wDayOfWeek];
    if (d.wYear != localTime(now).wYear)
        return dayOf(value);
    return to_wstring(d.wMonth) + L"月" + to_wstring(d.wDay) + L"日 周" + L"日一二三四五六"[d.wDayOfWeek];
}
time_t shortcut(int id, time_t now) {
    if (id == Tomorrow)
        return at(civil(now) + days(1), 9, 0);
    return now - now % 60 + (id == Ten ? 600 : id == Half ? 1800 : 3600);
}
int field(int id) {
    W s = textOf(item(id));
    if (s.empty() || s.size() > 2 || s.find_first_not_of(L"0123456789") != W::npos)
        return -1;
    int n = _wtoi(s.c_str());
    return n < (id == Hour ? 24 : 60) ? n : -1;
}
time_t candidate() {
    int h = field(Hour), m = field(Minute);
    return h < 0 || m < 0 ? -1 : at(selected, h, m);
}
W problem(time_t t, time_t now) {
    if (t < 0)
        return L"请输入有效时间（00:00–23:59）";
    if (t <= now)
        return L"时间已过，请选未来的时间";
    if (parseRepeat(textOf(item(Repeat))) == Recurrence{-1} && weekday(selected).iso_encoding() > 5)
        return L"工作日提醒请选择周一至周五";
    return {};
}
sys_days monthStart(sys_days date) {
    return year_month_day(date).year() / year_month_day(date).month() / 1;
}
sys_days cell(int index) {
    return first + days(index + 1 - int(weekday(first).iso_encoding()));
}
void refresh() {
    if (!open || filling)
        return;
    auto t = candidate();
    EnableWindow(item(Apply), problem(t, time(nullptr)).empty());
    InvalidateRect(editor, nullptr, FALSE);
    for (int id = Quarter; id <= LastQuarter; ++id)
        InvalidateRect(item(id), nullptr, FALSE);
}
void calendar() {
    auto today = civil(time(nullptr));
    EnableWindow(item(Previous), first > monthStart(today));
    EnableWindow(item(Next), first < sys_days(year(3000) / December / 1));
    auto stopDate = monthStart(selected) == first && selected >= today ? selected : max(first, today);
    for (int i = 0; i < 42; ++i) {
        auto h = item(FirstDay + i);
        auto date = cell(i);
        bool enabled = date >= today && date < sys_days(year(3001) / January / 1);
        EnableWindow(h, enabled);
        bool stop = date == stopDate;
        auto style = GetWindowLongW(h, GWL_STYLE);
        if (bool(style & WS_TABSTOP) != stop)
            SetWindowLongW(h, GWL_STYLE, stop ? style | WS_TABSTOP : style & ~WS_TABSTOP);
        auto d = year_month_day(date);
        W name = to_wstring(int(d.year())) + L"年" + to_wstring(unsigned(d.month())) + L"月" +
                 to_wstring(unsigned(d.day())) + L"日";
        if (textOf(h) != name)
            SetWindowTextW(h, name.c_str());
        InvalidateRect(h, nullptr, FALSE);
    }
    refresh();
}
void choose(sys_days date) {
    selected = date;
    first = monthStart(date);
    calendar();
}
void fill(time_t value) {
    auto d = localTime(value);
    filling = true;
    SetWindowTextW(item(Hour), two(d.wHour).c_str());
    SetWindowTextW(item(Minute), two(d.wMinute).c_str());
    filling = false;
    choose(civil(value));
}
void focusField(int id) {
    SetFocus(item(id));
    SendMessageW(item(id), EM_SETSEL, 0, -1);
}
void show(bool visible) {
    open = visible;
    bool redraw = IsWindowVisible(editor);
    if (redraw)
        SendMessageW(editor, WM_SETREDRAW, FALSE, 0);
    for (int id : {Input, Mode, Hide, Fold, Alarm, Date, Repeat, Choices, Submit})
        ShowWindow(GetDlgItem(editor, id), visible || (id == Mode && editing >= 0) ? SW_HIDE : SW_SHOWNA);
    for (int id = Cancel; id <= Apply; ++id)
        ShowWindow(item(id), visible ? SW_SHOWNA : SW_HIDE);
    if (visible) {
        fill(due);
        auto today = civil(time(nullptr));
        if (selected < today)
            choose(today);
    }
    if (redraw)
        SendMessageW(editor, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(editor, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    if (redraw)
        SetFocus(visible ? item(FirstDay + int((selected - cell(0)).count())) : item(Date));
}
void step(int id, int delta) {
    int limit = id == Hour ? 24 : 60;
    int n = (max(0, field(id)) + limit + delta % limit) % limit;
    SetWindowTextW(item(id), two(n).c_str());
    focusField(id);
}
void command(int id, int event) {
    if (!open || filling)
        return;
    if (id == Hour || id == Minute) {
        if (event == EN_KILLFOCUS && field(id) >= 0 && textOf(item(id)).size() == 1)
            SetWindowTextW(item(id), two(field(id)).c_str());
        if (event == EN_CHANGE || event == EN_SETFOCUS || event == EN_KILLFOCUS)
            refresh();
    } else if (id == Cancel)
        show(false);
    else if (id == Apply) {
        auto t = candidate();
        if (!problem(t, time(nullptr)).empty()) {
            refresh();
            return;
        }
        due = t;
        SetWindowTextW(item(Date), stamp(due).c_str());
        show(false);
    } else if (id >= Ten && id <= Tomorrow)
        fill(shortcut(id, time(nullptr)));
    else if (id == Now)
        choose(civil(time(nullptr)));
    else if (id == Previous || id == Next) {
        first = year_month_day(first) + months(id == Previous ? -1 : 1);
        calendar();
    } else if (id >= FirstDay && id <= LastDay) {
        auto d = cell(id - FirstDay);
        choose(d);
        SetFocus(item(FirstDay + int((selected - cell(0)).count())));
    } else if (id >= Quarter && id <= LastQuarter) {
        SetWindowTextW(item(Minute), two((id - Quarter) * 15).c_str());
    } else if (id == HourUp || id == MinuteUp || id == HourDown || id == MinuteDown)
        step(id == HourUp || id == HourDown ? Hour : Minute, id <= MinuteUp ? 1 : -1);
}

LRESULT CALLBACK editProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    int id = GetDlgCtrlID(h);
    if (m == WM_MOUSEWHEEL) {
        static int deltas[2]{};
        auto &delta = deltas[id - Hour];
        delta += GET_WHEEL_DELTA_WPARAM(w);
        if (abs(delta) >= WHEEL_DELTA) {
            step(id, delta / WHEEL_DELTA);
            delta %= WHEEL_DELTA;
        }
        return 0;
    }
    if (m == WM_CHAR && id == Hour && (w == ':' || w == L'：') && field(id) >= 0) {
        focusField(Minute);
        return 0;
    }
    if (m == WM_CHAR && id == Minute && (w == ':' || w == L'：'))
        return 0;
    auto result = DefSubclassProc(h, m, w, l);
    if (m == WM_SETFOCUS || m == WM_LBUTTONUP)
        SendMessageW(h, EM_SETSEL, 0, -1);
    if (m == WM_CHAR && w >= '0' && w <= '9' && textOf(h).size() == 2) {
        if (field(id) < 0)
            focusField(id);
        else if (id == Hour)
            focusField(Minute);
    }
    return result;
}
bool key(MSG &msg) {
    int id = GetDlgCtrlID(msg.hwnd);
    auto k = msg.wParam;
    // Allow typing 0930 straight after opening the picker or choosing a day.
    if (id != Hour && id != Minute && GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_SHIFT) >= 0 &&
        ((k >= '0' && k <= '9') || (k >= VK_NUMPAD0 && k <= VK_NUMPAD9))) {
        focusField(Hour);
        SendMessageW(item(Hour), WM_CHAR, k >= VK_NUMPAD0 ? '0' + k - VK_NUMPAD0 : k, 0);
        return true;
    }
    if (k == VK_ESCAPE)
        show(false);
    else if (k == VK_TAB)
        return IsDialogMessageW(editor, &msg);
    else if (k == VK_RETURN) {
        if (id == Hour || id == Minute ||
            (id >= FirstDay && id <= LastDay && cell(id - FirstDay) == selected) ||
            GetKeyState(VK_CONTROL) < 0)
            command(Apply, 0);
        else
            SendMessageW(msg.hwnd, BM_CLICK, 0, 0);
    } else if (id == Hour || id == Minute) {
        if (k == VK_UP || k == VK_DOWN)
            step(id, (k == VK_UP ? 1 : -1) * (id == Minute && GetKeyState(VK_SHIFT) < 0 ? 5 : 1));
        else if (k == VK_LEFT && id == Minute)
            focusField(Hour);
        else if (k == VK_RIGHT && id == Hour)
            focusField(Minute);
        else if (k == 'A' && GetKeyState(VK_CONTROL) < 0)
            focusField(id);
        else
            return false;
    } else if (id >= FirstDay && id <= LastDay && k >= VK_LEFT && k <= VK_DOWN) {
        auto date = cell(id - FirstDay) + days(k == VK_LEFT ? -1 : k == VK_RIGHT ? 1 : k == VK_UP ? -7 : 7);
        if (date >= civil(time(nullptr)) && date < sys_days(year(3001) / January / 1)) {
            choose(date);
            SetFocus(item(FirstDay + int((selected - cell(0)).count())));
        }
    } else
        return false;
    return true;
}

struct Panel {
    int w = min(460, book.composer.w - 24), h = min(428, book.composer.h - 24);
    int x = (book.composer.w - w) / 2, y = (book.composer.h - h) / 2;
    int split = w - 128, mid = w - 60, center = (h + 26) / 2;
    int col(int c) const {
        return 7 + (split - 14) * c / 7;
    }
    int row(int r) const {
        return 141 + (h - 201) * r / 6;
    }
};
void layout(auto move) {
    Panel p;
    auto put = [&](int id, int x, int y, int w, int h) { move(id, p.x + x, p.y + y, w, h); };
    put(Cancel, p.w - 52, 2, 50, 32);
    for (int i = 0; i < 4; ++i)
        put(Ten + i, p.w * i / 4, 40, p.w * (i + 1) / 4 - p.w * i / 4, 36);
    put(Previous, p.split - 68, 90, 30, 28);
    put(Next, p.split - 36, 90, 30, 28);
    put(Now, p.split - 113, 90, 43, 28);
    for (int i = 0; i < 42; ++i) {
        int a = i % 7, b = i / 7;
        put(FirstDay + i, p.col(a), p.row(b), p.col(a + 1) - p.col(a), p.row(b + 1) - p.row(b));
    }
    int dpi = GetDpiForWindow(editor);
    HFONT previous{};
    if (dpi != numberDpi) {
        previous = numbers;
        numberDpi = dpi;
        numbers = CreateFontW(-scale(editor, 23), 0, 0, 0, 600, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                              CLEARTYPE_QUALITY, 0, L"Segoe UI");
    }
    for (int i = 0; i < 2; ++i) {
        int x = p.mid + (i ? 6 : -50);
        put(HourUp + i, x, p.center - 66, 44, 30);
        put(Hour + i, x + 2, p.center - 31, 40, 31);
        SendMessageW(item(Hour + i), WM_SETFONT, WPARAM(numbers), TRUE);
        put(HourDown + i, x, p.center + 4, 44, 30);
        put(Quarter + i, x, p.center + 38, 44, 30);
        put(Quarter + 2 + i, x, p.center + 68, 44, 30);
    }
    if (previous)
        DeleteObject(previous);
    put(Apply, p.w - 98, p.h - 42, 98, 40);
}
void create(auto add) {
    add(editor, Cancel, L"取消");
    add(editor, Ten, L"10 分钟后");
    add(editor, Half, L"30 分钟后");
    add(editor, HourLater, L"1 小时后");
    add(editor, Tomorrow, L"明早 9 点");
    add(editor, Previous, L"上个月");
    add(editor, Next, L"下个月");
    add(editor, Now, L"今天");
    for (int id = FirstDay; id <= LastDay; ++id)
        add(editor, id, L"");
    add(editor, HourUp, L"增加小时");
    add(editor, MinuteUp, L"增加分钟");
    for (int id : {Hour, Minute}) {
        add(editor, id, L"", L"EDIT", ES_CENTER | ES_NUMBER);
        SendMessageW(item(id), EM_SETLIMITTEXT, 2, 0);
        SetWindowSubclass(item(id), editProc, 1, 0);
    }
    add(editor, HourDown, L"减少小时");
    add(editor, MinuteDown, L"减少分钟");
    for (int id = Quarter; id <= LastQuarter; ++id)
        add(editor, id, (L":" + two((id - Quarter) * 15)).c_str());
    add(editor, Apply, L"确定");
    for (int id = Cancel; id <= Apply; ++id)
        ShowWindow(item(id), SW_HIDE);
}
void paint(Glass &g) {
    Panel p;
    g.d->SetTransform(Matrix3x2F::Translation(float(p.x), float(p.y)));
    skin::icon(g, Date, 15, 18, skin::cobalt);
    g.text(L"提醒时间", 32, 3, 90, 19, ink, true);
    g.text(L"输入 0930 即可设为 09:30", 125, 11, p.w - 181, 12, muted);
    skin::card(g, 0, 84, p.split, p.h - 136);
    skin::card(g, p.split + 8, 84, 120, p.h - 136);
    auto month = year_month_day(first);
    g.text(to_wstring(int(month.year())) + L" 年 " + to_wstring(unsigned(month.month())) + L" 月", 13, 93,
           p.split - 128, 14, ink, true);
    for (int i = 0; i < 7; ++i)
        g.text(W(1, L"一二三四五六日"[i]), p.col(i), 120, p.col(i + 1) - p.col(i), 12,
               i < 5 ? muted : skin::cobalt, true, true);
    for (int i = 0; i < 2; ++i) {
        int x = p.mid + (i ? 6 : -50);
        g.text(i ? L"分钟" : L"小时", x, p.center - 91, 44, 12, muted, true, true);
        bool active = GetFocus() == item(Hour + i);
        g.box(x, p.center - 35, 44, 38, 8, skin::frost, 1,
              field(Hour + i) < 0 ? skin::rose
              : active            ? skin::cobalt
                                  : skin::border);
    }
    for (int y : {-20, -12})
        g.dot(p.mid, p.center + y, 1.55f, 1.55f, ink);
    auto t = candidate();
    W error = problem(t, time(nullptr));
    if (error.empty()) {
        g.text(dayOf(t) + L"  周" + L"日一二三四五六"[localTime(t).wDayOfWeek], 7, p.h - 34, 138, 14, ink,
               true);
        g.text(stamp(t).substr(12), 143, p.h - 37, 95, 19, skin::cobalt, true);
    } else
        g.text(error, 6, p.h - 33, p.w - 110, 13, skin::rose, true);
}
void button(Glass &g, const DRAWITEMSTRUCT &d, float w, float h) {
    int id = d.CtlID;
    bool disabled = d.itemState & ODS_DISABLED;
    bool hot = !disabled && (skin::hover == d.hwndItem || d.itemState & ODS_SELECTED);
    bool focus = d.itemState & ODS_FOCUS;
    bool chip = id >= Ten && id <= Tomorrow;
    bool plain = id == Apply || chip || id == Cancel;
    g.d->Clear(ColorF(plain ? background : skin::white));
    unsigned fg = skin::cobalt, fill = hot ? 0xddeaff : 0;
    float size = 13;
    W label = textOf(d.hwndItem);
    if (id == Date) {
        g.box(1, 1, w - 2, h - 2, 10, hot ? 0xddeaff : skin::frost, 1, focus ? skin::cobalt : skin::border);
        g.text(dateLabel(due, time(nullptr)), 11, h / 2 - 10, w - 90, 13, ink, true);
        g.text(stamp(due).substr(12), w - 80, h / 2 - 13, 51, 17, skin::cobalt, true, true);
        g.stroke(w - 21, h / 2 - 2, w - 17, h / 2 + 2, fg, 1.65f);
        g.stroke(w - 17, h / 2 + 2, w - 13, h / 2 - 2, fg, 1.65f);
        return;
    }
    if (id >= FirstDay && id <= LastDay) {
        auto date = cell(id - FirstDay);
        label = to_wstring(unsigned(year_month_day(date).day()));
        fg = disabled ? 0xb4c2d1 : monthStart(date) == first ? ink : muted;
        if (date == selected && !disabled) {
            focus = false;
            fill = skin::cobalt;
            fg = skin::white;
        } else if (date == civil(time(nullptr))) {
            fg = skin::cobalt;
            fill = hot ? 0xdce8ff : skin::pale;
        }
    } else if (id == Apply) {
        fg = disabled ? muted : skin::white;
        fill = disabled ? 0xcddff4 : hot ? 0x354ea2 : skin::cobalt;
        size = 14;
    } else if (chip)
        fill = hot ? 0xd0e1ff : skin::white;
    else if (id >= Quarter && id <= LastQuarter) {
        if (field(Minute) == (id - Quarter) * 15) {
            fg = skin::white;
            fill = skin::cobalt;
        } else
            fill = hot ? 0xd8e8ff : skin::frost;
    }
    if (fill || focus)
        g.box(2, 1.5f, w - 4, h - 3, plain ? 10 : 7, fill ? fill : skin::white, 1, focus ? 0x7b9cdc : 0);
    if (id == Previous || id == Next || (id >= HourUp && id <= MinuteDown)) {
        float x = w / 2, y = h / 2;
        if (disabled)
            fg = 0xbbcde2;
        for (int s : {-1, 1}) {
            if (id == Previous || id == Next) {
                int dx = id == Previous ? -2 : 2;
                g.stroke(x - dx, y + s * 4, x + dx, y, fg, 1.8f);
            } else {
                int dy = id <= MinuteUp ? -2 : 2;
                g.stroke(x + s * 5, y - dy, x, y + dy, fg, 1.8f);
            }
        }
        return;
    }
    g.text(label, 0, (h - size * 1.48f) / 2, w, size, fg, true, true);
}
} // namespace memo::schedule
