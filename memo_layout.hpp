#pragma once
namespace memo {
struct Surface {
    bool folded{};
    HWND focus{};
    ULONGLONG began{};
    int dpi{};
};
Surface surfaces[3];
int slotOf(HWND h) {
    return h == board ? 0 : h == editor ? 1 : 2;
}
Surface &surfaceOf(HWND h) {
    return surfaces[slotOf(h)];
}
WindowSize &expanded(HWND h) {
    static WindowSize reminder{width, alertHeight};
    return h == board ? book.panel : h == editor ? book.composer : reminder;
}
bool compact(HWND h) {
    return surfaceOf(h).folded;
}
WindowSize extent(HWND h) {
    return compact(h) ? WindowSize{148, 38} : expanded(h);
}
int dip(HWND h, int pixels) {
    return MulDiv(pixels, 96, GetDpiForWindow(h));
}
// Share geometry between hit testing, native controls and Direct2D.
struct Grid {
    int w, h, dx, dy, space, upper, shift, split;
    explicit Grid(HWND window) {
        auto size = expanded(window);
        w = size.w;
        h = size.h;
        dx = w - width;
        dy = h - (window == board ? 600 : 398);
        space = max(200, h - (historyOpen ? 274 : 261));
        upper = historyOpen ? clamp(MulDiv(space, book.historyShare, 1000), 80, space - 68)
                            : clamp(MulDiv(space, book.noteShare, 1000), 98, space - 110);
        shift = upper - (historyOpen ? 206 : 132);
        split = (historyOpen ? 416 : 295) + shift;
    }
};
constexpr UINT_PTR motionTimer = 3;
void animate(HWND h) {
    if (IsWindowVisible(h) && motionAllowed() && SetTimer(h, motionTimer, 33, nullptr))
        surfaceOf(h).began = GetTickCount64();
}
float motion(HWND h) {
    auto start = surfaceOf(h).began;
    return start ? min(1.f, (GetTickCount64() - start) / 680.f) : 1.f;
}
} // namespace memo
#include "memo_theme.hpp"
#include "memo_schedule.hpp"
namespace memo {
void layout(HWND h) {
    auto &state = surfaceOf(h);
    auto &font = typeface[slotOf(h)];
    auto dpi = int(GetDpiForWindow(h));
    HFONT old{};
    if (!font || dpi != state.dpi) {
        old = font;
        state.dpi = dpi;
        font = CreateFontW(-scale(h, h == alert ? 17 : 15), 0, 0, 0, h == alert ? 500 : 400, 0, 0, 0,
                           DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, skin::bodyFont());
    }
    auto move = [&](int id, int x, int y, int w, int b) {
        auto c = GetDlgItem(h, id);
        if (id < schedule::Cancel && HFONT(SendMessageW(c, WM_GETFONT, 0, 0)) != font)
            SendMessageW(c, WM_SETFONT, WPARAM(font), FALSE);
        // Keep the live edit, selection, visibility flags and reminder notifications intact.
        if (state.folded)
            x += 180;
        MoveWindow(c, scale(h, x), scale(h, y), scale(h, x + w) - scale(h, x), scale(h, y + b) - scale(h, y),
                   FALSE);
    };
    Grid a(h);
    int x = a.dx, y = a.dy, t = a.shift;
    if (h != alert) {
        move(Fold, (h == board ? 286 : 324) + x, 12, 32, 32);
        move(Hide, 362 + x, 12, 32, 32);
    }
    if (h == board) {
        move(Timeline, 20, 101, 94, 32);
        move(Talk, 120, 101, 94, 32);
        move(PreviousDay, 18, 148, 96, 34);
        move(NextDay, 294 + x, 148, 96, 34);
        move(Entries, 26, 201, 356 + x, 200 + t);
        SendMessageW(item(Entries), LB_SETITEMHEIGHT, 0, scale(h, 50));
        move(Body, 34, reviewing ? 207 : 436 + t, 340 + x, reviewing ? 313 + y : 84 + y - t);
        move(Archive, 134 + x / 3, 544 + y, 98 + x / 3, 40);
        move(Query, 174, 155, 202 + x, 24);
        move(Month, 20, 152, 126, 210);
        move(Today, 18, 544 + y, 108 + x / 3, 40);
        move(ExportDay, 240 + 2 * (x / 3), 544 + y, 150 + x - 2 * (x / 3), 40);
        move(Pin, 324 + x, 12, 32, 32);
        move(Agenda, 247 + x, 345 + t, 133, 34);
        move(Note, 34, 192, 340 + x, 84 + t);
        move(Quick, 300 + x, 151, 77, 32);
        move(Add, 290 + x, 300 + t, 100, 35);
        move(List, 26, 382 + t, 356 + x, 144 + y - t);
        SendMessageW(item(List), LB_SETITEMHEIGHT, 0, scale(h, 48));
        move(Toggle, 18, 544 + y, 146 + x / 3, 40);
        move(Edit, 172 + x / 3, 544 + y, 105 + x / 3, 40);
        move(Remove, 285 + 2 * (x / 3), 544 + y, 105 + x - 2 * (x / 3), 40);
    } else if (h == editor) {
        move(Mode, 20, 101, 112, 32);
        move(Input, 34, 158, 340 + x, (taskMode ? 64 : 132) + y);
        move(Alarm, 334 + x, 239 + y, 42, 32);
        move(Date, 103, 237 + y, 223 + x, 36);
        schedule::layout(move);
        move(Repeat, 118, 288 + y, 208 + x, 24);
        move(Choices, 335 + x, 285 + y, 30, 28);
        move(Submit, 245 + x, 342 + y, 145, 40);
    } else {
        move(Later, 17, 181, 120, 38);
        move(ViewTask, 142, 181, 62, 38);
        move(Ack, 209, 181, 85, 38);
        move(Finish, 299, 181, 92, 38);
    }
    if (old)
        DeleteObject(old);
    auto sz = extent(h);
    auto region =
        CreateRoundRectRgn(0, 0, scale(h, sz.w) + 1, scale(h, sz.h) + 1, scale(h, 36), scale(h, 36));
    if (!SetWindowRgn(h, region, FALSE))
        DeleteObject(region);
    RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}
void position(HWND h, POINT p, bool center = false) {
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    auto a = mi.rcWork;
    if (h != alert && !compact(h)) {
        auto &size = expanded(h);
        size.w = min(size.w, max(376, dip(h, a.right - a.left)));
        size.h = min(size.h, max(h == board ? 480 : 374, dip(h, a.bottom - a.top)));
    }
    int w = scale(h, extent(h).w), b = scale(h, extent(h).h);
    if (center)
        p = {(a.left + a.right - w) / 2, (a.top + a.bottom - b) / 2};
    if (h == alert || p.x == CW_USEDEFAULT)
        p = {a.right - w - scale(h, 20), h == alert ? a.bottom - b - scale(h, 20) : a.top + scale(h, 32)};
    if (h == alert && IsWindowVisible(bar)) {
        RECT ball{}, overlap{}, popup{p.x, p.y, p.x + w, p.y + b};
        GetWindowRect(bar, &ball);
        int gap = scale(h, 12);
        if (IntersectRect(&overlap, &popup, &ball)) {
            if (ball.top - gap - b >= a.top)
                p.y = ball.top - gap - b;
            else if (ball.left - gap - w >= a.left)
                p.x = ball.left - gap - w;
        }
    }
    SetWindowPos(h, h != board || book.top || compact(h) ? HWND_TOPMOST : HWND_NOTOPMOST,
                 clamp(p.x, a.left, max(a.left, a.right - w)), clamp(p.y, a.top, max(a.top, a.bottom - b)), w,
                 b, SWP_NOACTIVATE);
    layout(h);
}

void fold(HWND h, bool small) {
    auto &state = surfaceOf(h);
    if (h == alert || state.folded == small)
        return;
    if (small) {
        state.focus = GetFocus();
        if (!IsChild(h, state.focus) || GetDlgCtrlID(state.focus) == Fold)
            state.focus = h == editor ? item(Input) : historyOpen ? item(Timeline) : item(Note);
        SetFocus(h);
    }
    state.folded = small;
    RECT r{};
    GetWindowRect(h, &r);
    POINT anchor{r.left, r.top};
    HWND other = h == board ? editor : board;
    if (small && compact(other) && IsWindowVisible(other)) {
        RECT occupied{}, overlap{}, strip{r.left, r.top, r.left + scale(h, 148), r.top + scale(h, 38)};
        GetWindowRect(other, &occupied);
        if (IntersectRect(&overlap, &strip, &occupied)) {
            MONITORINFO mi{sizeof(MONITORINFO), {}, {}, 0};
            GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
            anchor.y = occupied.bottom + scale(h, 6) + scale(h, 38) <= mi.rcWork.bottom
                           ? occupied.bottom + scale(h, 6)
                           : occupied.top - scale(h, 44);
        }
    }
    position(h, anchor);
    if (!small && IsChild(h, state.focus) && IsWindowVisible(state.focus) && IsWindowEnabled(state.focus))
        SetFocus(state.focus);
    animate(h);
}
enum DragZone { None = 0, Left = 1, Right = 2, Top = 4, Bottom = 8, Divider = 16, Strip = 32 };
int zone(HWND h, int x, int y) {
    if (h == alert)
        return None;
    if (compact(h))
        return Strip;
    Grid a(h);
    int z = (x < 7 ? Left : x >= a.w - 7 ? Right : 0) | (y < 7 ? Top : y >= a.h - 7 ? Bottom : 0);
    if (x >= a.w - 20 && y >= a.h - 20)
        return Right | Bottom;
    if (h == board && !reviewing && abs(y - a.split) <= 5 && x >= 18 && x < a.w - 18)
        return Divider;
    return z;
}
struct Drag {
    HWND window{};
    int kind{};
    POINT origin{};
    RECT bounds{};
    int upper{};
    bool moved{};
} drag;
void beginDrag(HWND h, int kind, POINT p) {
    drag = {h, kind, p, {}, Grid(h).upper, false};
    GetWindowRect(h, &drag.bounds);
    SetCapture(h);
}
void dragTo(POINT p) {
    HWND h = drag.window;
    int x = p.x - drag.origin.x, y = p.y - drag.origin.y;
    auto r = drag.bounds;
    int z = drag.kind;
    if (!drag.moved && abs(x) < scale(h, 3) && abs(y) < scale(h, 3))
        return;
    drag.moved = true;
    if (z == Strip) {
        SetWindowPos(h, nullptr, r.left + x, r.top + y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOZORDER);
    } else if (z == Divider) {
        Grid a(h);
        int value = clamp(drag.upper + dip(h, y), historyOpen ? 80 : 98, a.space - (historyOpen ? 68 : 110));
        (historyOpen ? book.historyShare : book.noteShare) = MulDiv(value, 1000, a.space);
        layout(h);
    } else {
        int w = dip(h, r.right - r.left), b = dip(h, r.bottom - r.top);
        auto &sz = expanded(h);
        sz.w = clamp(w + dip(h, z & Left ? -x : z & Right ? x : 0), 376, 8192);
        sz.h = clamp(b + dip(h, z & Top ? -y : z & Bottom ? y : 0), h == board ? 480 : 374, 8192);
        position(h,
                 {z & Left ? r.right - scale(h, sz.w) : r.left, z & Top ? r.bottom - scale(h, sz.h) : r.top});
    }
}
void endDrag(HWND h, bool click) {
    if (drag.window != h)
        return;
    auto d = drag;
    drag = {};
    if (GetCapture() == h)
        ReleaseCapture();
    if (d.kind == Strip && !d.moved) {
        if (click)
            fold(h, false);
        return;
    }
    if (!d.moved)
        return;
    RECT r{};
    GetWindowRect(h, &r);
    if (d.kind == Strip)
        position(h, {r.left, r.top});
    if (h == board) {
        GetWindowRect(h, &r);
        book.x = r.left;
        book.y = r.top;
    }
    changed();
}
} // namespace memo
