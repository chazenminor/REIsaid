#pragma once
// The Memo surface is deliberately separate from the translation card palette.
namespace memo::skin {
constexpr unsigned white = 0xffffff, cobalt = 0x4764bd, pale = 0xe9effe, teal = 0x278378, rose = 0xc05167,
                   border = 0xcddff4, frost = 0xeaf4ff;
bool available(const wchar_t *name) {
    ComPtr<IDWriteFontCollection> collection;
    UINT32 index{};
    BOOL found{};
    return SUCCEEDED(fonts->GetSystemFontCollection(&collection)) &&
           SUCCEEDED(collection->FindFamilyName(name, &index, &found)) && found;
}
const wchar_t *bodyFont() {
    static auto name = available(L"Noto Sans SC") ? L"Noto Sans SC" : L"Microsoft YaHei UI";
    return name;
}
void typography(Glass &g) {
    g.family = bodyFont();
    g.emphasis = DWRITE_FONT_WEIGHT_MEDIUM;
    g.d->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
}
void heading(Glass &g, const W &s) {
    static auto name = available(L"Noto Serif SC") ? L"Noto Serif SC" : bodyFont();
    g.family = name;
    g.emphasis = DWRITE_FONT_WEIGHT_SEMI_BOLD;
    g.text(s, 21, 31, 210, 25, ink, true);
    typography(g);
}
void gradient(Glass &g, D2D1_RECT_F area, D2D1_POINT_2F a, D2D1_POINT_2F b,
              initializer_list<D2D1_GRADIENT_STOP> colors) {
    ComPtr<ID2D1GradientStopCollection> stops;
    ComPtr<ID2D1LinearGradientBrush> brush;
    if (SUCCEEDED(g.d->CreateGradientStopCollection(colors.begin(), UINT32(colors.size()), &stops)) &&
        SUCCEEDED(g.d->CreateLinearGradientBrush(LinearGradientBrushProperties(a, b), stops.Get(), &brush)))
        g.d->FillRectangle(area, brush.Get());
}
// Use the bundled still illustration. No album rotation, cropping files or network access.
void sky(Glass &g, int span, const W &date = {}) {
    static auto winter = decodeResource(209);
    ComPtr<ID2D1Bitmap> bitmap;
    auto r = RectF(0, 0, span, 166);
    g.box(0, 0, span, 166, 0, 0xdce9fc);
    if (winter && SUCCEEDED(g.d->CreateBitmapFromWicBitmap(winter.Get(), nullptr, &bitmap))) {
        g.d->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_ALIASED);
        g.d->DrawBitmap(bitmap.Get(), RectF(span - 247, -41, span + 43, 249), .97f,
                        D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        g.d->PopAxisAlignedClip();
    }
    gradient(g, r, Point2F(0, 0), Point2F(span - 131, 0),
             {{0, ColorF(0xcfe6ff)},
              {.6f, ColorF(0xd6ebff)},
              {.78f, ColorF(0xd6ebff, .89f)},
              {1, ColorF(0xd6ebff, 0.f)}});
    gradient(g, r, Point2F(0, 98), Point2F(0, 148),
             {{0, ColorF(background, 0.f)}, {.52f, ColorF(background, .37f)}, {1, ColorF(background)}});
    for (int i = 0; i < 3; ++i) {
        float x = 22 + i * 6;
        g.poly({{x, 27}, {x + 3, 17}, {x + 7, 17}, {x + 4, 27}}, i == 2 ? 0xe07181 : cobalt);
    }
    g.text(L"R E I   /   0 0", 49, 14, 102, 11, 0x526999, true);
    if (date.empty()) {
        g.stroke(134, 22, 174, 22, 0xb7cce8);
        g.dot(175, 22, 1.7f, 1.7f, 0x95afdb);
    } else
        g.text(date, 135, 14, 100, 12, muted, true);
}
void card(Glass &g, float x, float y, float w, float h, bool active = false) {
    g.box(x - 1, y + 3, w + 2, h, 16, 0x5974a8, .045f);
    g.box(x, y + 1, w, h, 15, 0x5974a8, .05f);
    g.box(x, y, w, h, 15, white, 1, active ? 0x9fb3ee : border);
}
void ring(Glass &g, float x, float y, float r, unsigned c, float weight = 1.5f) {
    g.pen->SetColor(ColorF(c));
    g.d->DrawEllipse(Ellipse(Point2F(x, y), r, r), g.pen.Get(), weight);
}
void icon(Glass &g, int id, float x, float y, unsigned c) {
    auto line = [&](float a, float b, float u, float v) { g.stroke(x + a, y + b, x + u, y + v, c, 1.55f); };
    auto box = [&](float a, float b, float w, float h) {
        g.pen->SetColor(ColorF(c));
        g.d->DrawRoundedRectangle(RoundedRect(RectF(x + a, y + b, x + a + w, y + b + h), 2.5f, 2.5f),
                                  g.pen.Get(), 1.45f);
    };
    switch (id) {
    case Fold:
        line(-6, 2, 6, 2);
        break;
    case Hide:
        line(-5, -5, 5, 5);
        line(-5, 5, 5, -5);
        break;
    case Pin:
        line(-1, -7, 7, 1);
        line(0, -6, -4, -1);
        line(6, 0, 1, 4);
        line(-6, -2, 2, 6);
        line(-2, 2, -6, 6);
        break;
    case Add:
        line(-6, 0, 6, 0);
        line(0, -6, 0, 6);
        break;
    case Toggle:
    case Finish:
    case Submit:
        g.stroke(x - 5, y, x - 1.5f, y + 3.5f, c, 1.95f);
        g.stroke(x - 1.5f, y + 3.5f, x + 5.5f, y - 4, c, 1.95f);
        break;
    case Note:
        box(-5, -7, 11, 14);
        line(-7, -3, -3, -3);
        line(-7, 2, -3, 2);
        line(-1, -3, 4, -3);
        line(-1, 0, 4, 0);
        break;
    case Talk:
        box(-7, -6, 14, 10);
        line(-4, 4, -5, 7);
        line(-5, 7, 0, 4);
        for (int j = -3; j <= 3; j += 3)
            g.dot(x + j, y - 1, .8f, .8f, c);
        break;
    case Edit:
    case Quick:
        line(-5, 2, 3, -6);
        line(3, -6, 6, -3);
        line(6, -3, -2, 5);
        line(-6, 6, -5, 2);
        line(-6, 6, -2, 5);
        line(1, -4, 4, -1);
        break;
    case Agenda:
    case Timeline:
    case Date:
        ring(g, x, y, 6.3f, c);
        line(0, -4, 0, .5f);
        line(0, 0, 3, 2);
        break;
    case Remove:
        line(-7, -4, 7, -4);
        line(-2, -6, 2, -6);
        line(-5, -4, -4, 6);
        line(5, -4, 4, 6);
        line(-4, 6, 4, 6);
        line(-1.5f, -2, -1.5f, 4);
        line(1.5f, -2, 1.5f, 4);
        break;
    case Archive:
        ring(g, x - 1, y - 1, 5, c);
        line(2.5f, 2.5f, 7, 7);
        break;
    case Mode:
    case Repeat:
        line(-6, -3, 6, -3);
        line(3, -6, 6, -3);
        line(-6, 3, 6, 3);
        line(-6, 3, -3, 6);
        break;
    case ExportDay:
        line(0, -6, 0, 3);
        line(-4, -1, 0, 3);
        line(0, 3, 4, -1);
        line(-6, 6, 6, 6);
        break;
    }
}
// The native list keeps its normal text selection, keyboard and double-click behavior.
// Confirm a direct checkbox click on release, against the same task, not a stale row.
LRESULT CALLBACK checks(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    static uint64_t pressed = 0;
    auto hit = [&]() -> int {
        auto pos = SendMessageW(h, LB_ITEMFROMPOINT, 0, l);
        int i = LOWORD(pos);
        RECT r{};
        if (HIWORD(pos) || i >= int(book.tasks.size()) ||
            SendMessageW(h, LB_GETITEMRECT, i, LPARAM(&r)) == LB_ERR)
            return -1;
        int dx = GET_X_LPARAM(l) - scale(h, 20), dy = GET_Y_LPARAM(l) - (r.top + r.bottom) / 2;
        return abs(dx) <= scale(h, 13) && abs(dy) <= scale(h, 13) ? i : -1;
    };
    if (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK) {
        int i = hit();
        if (i >= 0) {
            if (m == WM_LBUTTONDBLCLK)
                return 0;
            pressed = book.tasks[i].id;
            SetCapture(h);
            SetFocus(h);
            return 0;
        }
    }
    if (m == WM_LBUTTONUP && pressed) {
        auto target = pressed;
        int i = hit();
        ReleaseCapture();
        if (i >= 0 && book.tasks[i].id == target) {
            SendMessageW(h, LB_SETCURSEL, i, 0);
            SendMessageW(board, WM_COMMAND, MAKEWPARAM(List, LBN_SELCHANGE), LPARAM(h));
            SendMessageW(board, WM_COMMAND, Toggle, 0);
        }
        return 0;
    }
    if (m == WM_CAPTURECHANGED)
        pressed = 0;
    if (m == WM_MOUSEMOVE && hit() >= 0)
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
    return DefSubclassProc(h, m, w, l);
}
// Keep native text editing, IME, and keyboard navigation. Reserve scrollbar space only on overflow.
LRESULT CALLBACK scrollWhenNeeded(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_PAINT || m == WM_PRINTCLIENT) {
        RECT r{};
        GetClientRect(h, &r);
        HDC dc = GetDC(h);
        auto old = SelectObject(dc, HFONT(SendMessageW(h, WM_GETFONT, 0, 0)));
        TEXTMETRICW tm{};
        GetTextMetricsW(dc, &tm);
        SelectObject(dc, old);
        ReleaseDC(h, dc);
        if (tm.tmHeight && r.bottom > 0) {
            bool overflow = SendMessageW(h, EM_GETLINECOUNT, 0, 0) * tm.tmHeight > r.bottom;
            if (overflow != bool(GetWindowLongW(h, GWL_STYLE) & WS_VSCROLL))
                ShowScrollBar(h, SB_VERT, overflow);
        }
    }
    return DefSubclassProc(h, m, w, l);
}
HWND hover{};
LRESULT CALLBACK track(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_MOUSEMOVE && hover != h) {
        TRACKMOUSEEVENT e{sizeof e, TME_LEAVE, h, 0};
        TrackMouseEvent(&e);
        hover = h;
        InvalidateRect(h, nullptr, FALSE);
    }
    if (m == WM_MOUSELEAVE || m == WM_SHOWWINDOW || m == WM_ENABLE) {
        if (hover == h)
            hover = nullptr;
        InvalidateRect(h, nullptr, FALSE);
    }
    if (m == WM_SETCURSOR && IsWindowEnabled(h)) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
    }
    return DefSubclassProc(h, m, w, l);
}
void button(Glass &g, const DRAWITEMSTRUCT &d, float w, float h) {
    int id = d.CtlID;
    bool off = d.itemState & ODS_DISABLED, hot = hover == d.hwndItem && !off,
         pressed = d.itemState & ODS_SELECTED;
    bool top = id == Fold || id == Pin || id == Hide || id == Timeline || id == Talk || id == Mode;
    bool blueButton = id == Submit || id == Finish || id == Add || id == ExportDay || (id == Pin && book.top);
    bool destructive = id == Remove || (id == Hide && hot);
    bool bare = id == Agenda || id == Quick;
    unsigned fg = off            ? 0x97a6bf
                  : blueButton   ? white
                  : destructive  ? rose
                  : top          ? 0x334b78
                  : id == Toggle ? teal
                                 : cobalt;
    unsigned fill = blueButton           ? (hot ? 0x354ea2 : cobalt)
                    : id == Toggle       ? (hot ? 0xceeee7 : 0xe1f4ef)
                    : destructive && hot ? 0xffe8ed
                    : hot                ? 0xdfe9ff
                    : bare               ? 0xf3f6ff
                                         : white;
    if (pressed)
        fill = blueButton ? 0x2a408c : 0xd1defc;
    if (off)
        fill = 0xe8eef7;
    g.d->Clear(ColorF(id == Quick ? white : id == Agenda ? frost : background));
    if (id == Alarm || id == Choices) {
        g.d->Clear(ColorF(id == Alarm ? white : frost));
        bool focus = (d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT);
        if (id == Alarm) {
            unsigned fill = alarmOn ? (hot ? 0x3859af : cobalt) : (hot ? 0x91aaca : 0xafc4dc);
            g.box(3, h / 2 - 10, 36, 20, 10, fill, 1, focus ? ink : 0);
            g.dot(alarmOn ? 29 : 13, h / 2, 7, 7, white);
        } else {
            if (hot || focus)
                g.box(1, 1, w - 2, h - 2, 7, 0xd5e7ff);
            float x = w / 2, y = h / 2;
            g.stroke(x - 4, y - 2, x, y + 2, off ? muted : cobalt, 1.7f);
            g.stroke(x, y + 2, x + 4, y - 2, off ? muted : cobalt, 1.7f);
        }
        return;
    }
    if (top) {
        POINT p{};
        MapWindowPoints(d.hwndItem, GetParent(d.hwndItem), &p, 1);
        float k = 96.f / GetDpiForWindow(d.hwndItem);
        g.d->SetTransform(Matrix3x2F::Translation(-p.x * k, -p.y * k));
        sky(g, expanded(GetParent(d.hwndItem)).w);
        g.d->SetTransform(Matrix3x2F::Identity());
    }
    bool round = id == Fold || id == Pin || id == Hide;
    float radius = round ? h / 2 - 1 : top ? 14 : 10;
    unsigned edge = (d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT) ? 0x93ade5 : 0;
    if (!bare || hot)
        g.box(1, 1, w - 2, h - 2, radius, fill, top && !blueButton && !hot ? .94f : 1.f, edge);
    else if (edge)
        g.box(1, 1, w - 2, h - 2, radius, fill, .45f, edge);
    if (round) {
        icon(g, id, w / 2, h / 2, fg);
        return;
    }
    W label = textOf(d.hwndItem);
    if (id == Add)
        label = L"新待办";
    bool symbol = id == Talk || id == Timeline || id == Mode || id == Add || id == Toggle || id == Edit ||
                  id == Remove || id == Quick || id == Archive || id == Finish || id == Submit ||
                  id == ExportDay;
    float size = (top || bare || id == PreviousDay || id == NextDay || id == Archive) ? 13.f : 14.f;
    if (id == Toggle && label == L"重新打开")
        id = Repeat;
    if (symbol)
        icon(g, id, (w - label.size() * size - 22) / 2 + 7, h / 2, fg);
    g.text(label, symbol ? 19 : 0, (h - size * 1.48f) / 2, w - (symbol ? 19 : 0), size, fg, true, true);
}
} // namespace memo::skin
