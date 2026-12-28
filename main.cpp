#include "card.hpp"
#include <set>
#include "memo.hpp"
#include "toolbar.hpp"
#include <psapi.h>
NOTIFYICONDATAW tray{};
HHOOK hook;
atomic_int readers = 0;
bool quietSelection(const Job &j) {
    if (j.manual)
        return false;
    switch (j.issue) {
    case CaptureIssue::None:
    case CaptureIssue::NoText:
    case CaptureIssue::Protected:
    case CaptureIssue::Blocked:
    case CaptureIssue::CopyDisabled:
        return true;
    default:
        return false;
    }
}
W issueLabel(CaptureIssue issue) {
    switch (issue) {
    case CaptureIssue::Protected:
        return L"受保护输入，已停止取词";
    case CaptureIssue::Blocked:
        return L"无法验证焦点，请重新划选";
    case CaptureIssue::Clipboard:
        return L"为保留剪贴板内容，已跳过模拟复制";
    case CaptureIssue::CopyDisabled:
        return L"模拟复制已关闭，请用截图";
    case CaptureIssue::Busy:
        return L"剪贴板或按键忙，请重试";
    case CaptureIssue::Limit:
        return L"选文过长，请分段划选";
    case CaptureIssue::Changed:
        return L"剪贴板未能完整恢复";
    default:
        return L"未读到选文，可用截图翻译";
    }
}
POINT startPt{}, endPt{}, downPt{};
bool dragging = false, held = false, selecting = false, choosingFile = false;
bool secondClick = false;
DWORD lastClick = 0;
HWND dragRoot = nullptr;
POINT lastPoint{};

HWND pendingSrc = nullptr;
unsigned pendingId = 0;
UINT restarted;
void tip(const W &s) {
    tray.uFlags = NIF_INFO;
    wcscpy_s(tray.szInfoTitle, L"零语 · REIsaid");
    wcsncpy_s(tray.szInfo, s.c_str(), _TRUNCATE);
    tray.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &tray);
}
void acquire(HWND src, POINT pt, bool manual, bool deep) {
    auto path = process(src);
    if (path.empty() || path == process(mainWin))
        return;
    auto it = cfg.apps.find(path);
    Rule rule = it == cfg.apps.end() ? Rule{} : it->second;
    if (!manual && !cfg.allows(path))
        return;
    if (cfg.model.empty()) {
        if (manual)
            editSettings();
        return;
    }
    if (manual)
        dismiss();
    if (selecting) {
        pendingSrc = src;
        pendingId = serial;
        endPt = pt;
        SetTimer(mainWin, manual ? 2 : 1, 100, nullptr);
        return;
    }
    if (readers >= 2) {
        reportState(State::Failed, L"阅读器未响应，请用截图翻译", path);
        return;
    }
    if (state != State::Sending)
        reportState(State::Reading, L"正在读取选区…", path);
    SetTimer(mainWin, 11, 3500, nullptr);
    ++readers;
    Job j;
    j.id = serial;
    j.src = src;
    j.path = path;
    j.rule = rule;
    j.pt = pt;
    j.manual = manual;
    j.deep = deep;
    selecting = true;
    auto epoch = ++selectionEpoch;
    j.epoch = epoch;
    thread([j, epoch]() mutable {
        Apartment a;
        try {
            if (!obtain(j))
                j.text.clear();
        } catch (...) {
            j.text.clear();
        }
        --readers;
        auto q = new Job(std::move(j));
        if (!PostMessageW(mainWin, SELECTED, epoch, (LPARAM)q))
            delete q;
    }).detach();
}
void dismiss() {
    KillTimer(mainWin, 1);
    KillTimer(mainWin, 2);
    pendingSrc = nullptr;
    ++selectionEpoch;
    if (selecting) {
        selecting = false;
        KillTimer(mainWin, 11);
    }
    if (state == State::Reading || (!pinned && state == State::Sending))
        reportState(State::Ready);
    if (!pinned)
        closeCard();
}
LRESULT CALLBACK mouseEvent(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && !choosingFile && w != WM_MOUSEMOVE && !IsWindowVisible(overlay)) {
        auto p = ((MSLLHOOKSTRUCT *)l)->pt;
        auto hit = WindowFromPoint(p);
        bool inside = hit == card || hit == bar || memo::owns(hit);
        if (w == WM_LBUTTONDOWN) {
            held = !inside;
            auto root = GetAncestor(hit, GA_ROOT);
            RECT client{};
            POINT local = p;
            bool clientDown = held && root && GetClientRect(root, &client) && ScreenToClient(root, &local) &&
                              PtInRect(&client, local);
            downPt = p;
            DWORD now = GetTickCount();
            secondClick = clientDown && dragRoot == root && now - lastClick <= GetDoubleClickTime() &&
                          abs(p.x - lastPoint.x) <= GetSystemMetrics(SM_CXDOUBLECLK) / 2 &&
                          abs(p.y - lastPoint.y) <= GetSystemMetrics(SM_CYDOUBLECLK) / 2;
            dragRoot = clientDown ? root : nullptr;
            lastClick = now;
            lastPoint = p;
            if (held)
                PostMessageW(mainWin, DISMISS, 0, 0);
        } else if (w == WM_LBUTTONUP && held) {
            held = false;
            if (cfg.automatic && !inside && dragRoot && dragRoot == GetForegroundWindow() &&
                dragRoot == GetAncestor(hit, GA_ROOT) &&
                (secondClick || abs(p.x - downPt.x) > 4 || abs(p.y - downPt.y) > 4)) {
                PostMessageW(mainWin, WM_APP + 6, (WPARAM)dragRoot, MAKELPARAM(p.x, p.y));
            }
        } else if (!inside && (w == WM_MOUSEWHEEL || w == WM_RBUTTONDOWN || w == WM_MBUTTONDOWN))
            PostMessageW(mainWin, DISMISS, 0, 0);
    }
    return CallNextHookEx(nullptr, code, w, l);
}
RECT region() {
    return {min(startPt.x, endPt.x), min(startPt.y, endPt.y), max(startPt.x, endPt.x),
            max(startPt.y, endPt.y)};
}
void notice(POINT pt, W msg, W label) {
    reportState(State::Failed, label.empty() ? L"请查看译窗提示" : label);
    pendingReply = false;
    active = {};
    clearViews();
    output = std::move(msg);
    present(Phase::Notice);
    showAt(pt);
}
constexpr UINT pictureReady = WM_APP + 8;
atomic_bool loadingFile = false;
bool startPicture(W path, bool deep, POINT point) {
    if (loadingFile.exchange(true))
        return false;
    dismiss();
    active = {};
    active.pt = point;
    active.id = ++serial;
    active.deep = deep;
    active.whole = true;
    clearViews();
    output = L"正在读取整张图片…";
    reportState(State::Sending, output);
    present(Phase::Waiting);
    showAt(point);
    thread([path = std::move(path), id = active.id] {
        Apartment apt;
        auto result = make_unique<W>();
        try {
            *result = wide(wholeImage(path));
        } catch (...) {
        }
        loadingFile = false;
        if (PostMessageW(mainWin, pictureReady, id, (LPARAM)result.get()))
            result.release();
    }).detach();
    return true;
}
void exportMarkdown() {
    if (choosingFile || !canExport())
        return;
    const auto id = active.id;
    struct Busy {
        Busy() {
            choosingFile = true;
            held = false;
            KillTimer(mainWin, 1);
            KillTimer(mainWin, 2);
            pendingSrc = nullptr;
        }
        ~Busy() { choosingFile = false; }
    } busy;
    W error = L"导出笔记失败，请稍后重试。";
    auto result = notes::Result::Error;
    try {
        result = notes::saveAs(card, snapshotNote(), error);
    } catch (...) {
    }
    if (result == notes::Result::Error)
        MessageBoxW(card, error.c_str(), L"零语 · REIsaid", MB_ICONERROR | MB_OK);
    if (active.id == id && result == notes::Result::Saved) {
        copyHint.clear();
        exportHint = L"已保存";
        SetTimer(card, hintTimer, 1600, nullptr);
        InvalidateRect(card, nullptr, FALSE);
    }
}
void choosePicture(W path) {
    if (cfg.model.empty()) {
        editSettings();
        return;
    }
    if (loadingFile || choosingFile)
        return;
    struct Picker {
        Picker() {
            choosingFile = true;
            held = false;
            dismiss();
        }
        ~Picker() { choosingFile = false; }
    } picker;
    if (path.empty()) {
        wchar_t selected[32768]{};
        OPENFILENAMEW of{};
        of.lStructSize = sizeof of;
        of.hwndOwner = mainWin;
        of.lpstrFile = selected;
        of.nMaxFile = 32768;
        of.lpstrTitle = L"打开一张图片 · 下一步选择翻译或解读";
        of.lpstrFilter = L"图片 (PNG / JPEG / BMP / TIFF)\0*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff\0\0";
        of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT;
        if (!GetOpenFileNameW(&of))
            return;
        path = selected;
    }
    POINT p;
    GetCursorPos(&p);
    auto m = CreatePopupMenu();
    W title = fs::path(path).filename().wstring();
    if (title.size() > 36)
        title = title.substr(0, 32) + L"…";
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, title.c_str());
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"选择操作后，整张图片将发送至已配置的模型");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 1, L"整图翻译");
    AppendMenuW(m, MF_STRING, 2, L"整图解读");
    AppendMenuW(m, MF_STRING, 3, L"取消");
    SetForegroundWindow(mainWin);
    int pick = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, mainWin, nullptr);
    DestroyMenu(m);
    if (pick == 1 || pick == 2)
        startPicture(std::move(path), pick == 2, p);
}
HBITMAP (*captureRegion)(RECT) = grab;
void finishShot(bool send) {
    if (!IsWindowVisible(overlay))
        return;
    RECT r = region();
    POINT p{r.left, r.top};
    ClientToScreen(overlay, &p);
    OffsetRect(&r, p.x - r.left, p.y - r.top);
    dragging = false;
    ReleaseCapture();
    ShowWindow(overlay, SW_HIDE);
    if (!send) {
        if (barWanted)
            ShowWindow(bar, SW_SHOWNOACTIVATE);
        if (pinned) {
            ShowWindow(card, SW_SHOWNOACTIVATE);
            fitCard();
        }
        return;
    }
    DwmFlush();
    auto bmp = captureRegion(r);
    if (barWanted)
        ShowWindow(bar, SW_SHOWNOACTIVATE);
    if (pinned)
        ShowWindow(card, SW_SHOWNOACTIVATE);
    if (!bmp) {
        notice(p, L"请重新框选，最大支持 1600 万像素。");
        return;
    }
    Job j;
    j.manual = true;
    j.pt = {r.right, r.bottom};
    j.id = ++serial;
    try {
        j.image = wide(png(bmp));
    } catch (...) {
    }
    DeleteObject(bmp);
    if (j.image.empty())
        notice(p, L"图片编码失败或体积过大，请缩小范围。");
    else
        request(std::move(j));
}
LRESULT CALLBACK overlayProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    switch (m) {
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE)
            finishShot(false);
        return 0;
    case WM_KEYDOWN:
        if (w == VK_ESCAPE)
            finishShot(false);
        return 0;
    case WM_RBUTTONDOWN:
    case WM_CLOSE:
        finishShot(false);
        return 0;
    case WM_LBUTTONDOWN:
        dragging = true;
        startPt = endPt = p;
        SetCapture(h);
        return 0;
    case WM_MOUSEMOVE:
        if (dragging) {
            endPt = p;
            InvalidateRect(h, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONUP:
        if (dragging) {
            endPt = p;
            finishShot(true);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT a;
        GetClientRect(h, &a);
        FillRect(dc, &a, (HBRUSH)GetStockObject(BLACK_BRUSH));
        if (!dragging) {
            RECT area{};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
            MapWindowPoints(nullptr, h, (POINT *)&area, 2);
            area.top += px(48);
            area.bottom = area.top + px(36);
            SelectObject(dc, bold);
            SetTextColor(dc, RGB(255, 255, 255));
            SetBkMode(dc, TRANSPARENT);
            DrawTextW(dc, L"拖动框选要翻译的区域，松开发送   ·   Esc 或右键取消", -1, &area,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        if (dragging) {
            RECT r = region();
            HBRUSH b = CreateSolidBrush(RGB(255, 0, 255));
            FillRect(dc, &r, b);
            DeleteObject(b);
            b = CreateSolidBrush(RGB(130, 210, 255));
            FrameRect(dc, &r, b);
            DeleteObject(b);
        }
        EndPaint(h, &ps);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
void beginShot() {
    if (cfg.model.empty()) {
        editSettings();
        return;
    }
    dismiss();
    held = false;
    ShowWindow(card, SW_HIDE);
    expandBar(false);
    ShowWindow(bar, SW_HIDE);
    SetWindowPos(overlay, HWND_TOPMOST, GetSystemMetrics(SM_XVIRTUALSCREEN),
                 GetSystemMetrics(SM_YVIRTUALSCREEN), GetSystemMetrics(SM_CXVIRTUALSCREEN),
                 GetSystemMetrics(SM_CYVIRTUALSCREEN), SWP_SHOWWINDOW);
    InvalidateRect(overlay, nullptr, FALSE);
    SetForegroundWindow(overlay);
    SetFocus(overlay);
}
int trayResource(State s) {
    if (hud::active(s)) return 2;
    if (s == State::Done) return 3;
    if (s == State::Failed) return 4;
    return 1;
}
HICON trayIcon(int resource) {
    // Shared handles live for the process lifetime. Never decode on animation ticks.
    auto module = GetModuleHandleW(nullptr);
    auto icon = (HICON)LoadImageW(module, MAKEINTRESOURCEW(resource), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    return icon ? icon : LoadIconW(module, MAKEINTRESOURCEW(1));
}
void syncTray(State next) {
    if (!tray.hWnd) return;
    auto icon = trayIcon(trayResource(next));
    if (tray.hIcon == icon) return;
    tray.hIcon = icon;
    tray.uFlags = NIF_ICON | NIF_TIP;
    const wchar_t *label = hud::active(next) ? L"处理中" : next == State::Done ? L"已完成" :
                           next == State::Failed ? L"请查看提示" : L"待机";
    swprintf_s(tray.szTip, L"零语 Memo · %ls  |  Alt+M 便签  Alt+N 速记", label);
    Shell_NotifyIconW(NIM_MODIFY, &tray);
}
void registerTray() {
    tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    tray.hWnd = mainWin;
    tray.cbSize = sizeof tray;
    tray.uID = 1;
    tray.uCallbackMessage = TRAY;
    if (!tray.szTip[0])
        wcscpy_s(tray.szTip, L"零语 Memo  |  Alt+M 便签  Alt+N 速记");
    Shell_NotifyIconW(NIM_ADD, &tray);
}
void toggleGlobal() {
    cfg.automatic = !cfg.automatic;
    draft.automatic = cfg.automatic;
    if (!cfg.automatic)
        dismiss();
    if (!hud::active(state))
        reportState(State::Ready);
    else {
        SetPropW(bar, L"REIsaid.Global", (HANDLE)(INT_PTR)(cfg.automatic ? 1 : 2));
        InvalidateRect(bar, nullptr, FALSE);
    }
    try {
        save(cfg);
        tip(cfg.automatic ? L"已恢复全局自动划词。" : L"已暂停全局自动划词，仍可手动翻译。");
    } catch (...) {
        tip(L"全局开关仅本次生效，无法保存设置。");
    }
}
constexpr UINT_PTR portraitTimer = 15;
void schedulePortrait() {
    KillTimer(mainWin, portraitTimer);
    if (cfg.rotatePortrait && !SetTimer(mainWin, portraitTimer, cycleSeconds[cfg.interval] * 1000, nullptr))
        tip(L"无法启动头像轮换，请尝试重新开启。");
}
void switchPortrait(int index, bool rotate, bool persist) {
    if (!portraitPixels(index)) {
        tip(L"头像资源读取失败。");
        return;
    }
    if (persist) {
        auto changed = cfg;
        changed.portrait = index;
        changed.rotatePortrait = rotate;
        try {
            save(changed);
        } catch (...) {
            tip(L"未能保存头像设置。");
            return;
        }
    }
    cfg.portrait = draft.portrait = index;
    cfg.rotatePortrait = draft.rotatePortrait = rotate;
    if (persist)
        schedulePortrait();
    for (auto h : {bar, card, settings})
        InvalidateRect(h, nullptr, FALSE);
}
constexpr int frameCommand = 100, intervalCommand = 120, folderCommand = 140, builtinCommand = 141;
int nextPortrait() {
    int first = cfg.frame && cfg.album.empty() ? smallPortraitCount : 0;
    return cfg.portrait < first || cfg.portrait + 1 >= portraitCount ? first : cfg.portrait + 1;
}
void frameOption(int choice) {
    W folder;
    if (choice == folderCommand) {
        folder = album::chooseFolder();
        if (folder.empty()) return;
    }
    Config changed = cfg;
    if (choice >= frameCommand && choice < frameCommand + int(size(frameSizes))) changed.frame = choice - frameCommand;
    else if (choice >= intervalCommand && choice < intervalCommand + int(size(cycleSeconds))) {
        changed.interval = choice - intervalCommand;
        changed.rotatePortrait = true;
    } else if (choice == folderCommand) {
        changed.album = folder;
        if (!changed.frame) changed.frame = 2;
        changed.rotatePortrait = true;
    } else if (choice == builtinCommand) changed.album.clear();
    else return;
    if (changed.frame && changed.album.empty() && changed.rotatePortrait && changed.portrait < smallPortraitCount)
        changed.portrait = smallPortraitCount;
    try { save(changed); } catch (...) { tip(L"无法保存相框设置。"); return; }
    bool reload = changed.album != cfg.album || choice == folderCommand || !changed.frame;
    cfg.portrait = draft.portrait = changed.portrait;
    for (auto h : {card, settings}) InvalidateRect(h, nullptr, FALSE);
    cfg.frame = draft.frame = changed.frame;
    cfg.album = draft.album = changed.album;
    cfg.interval = draft.interval = changed.interval;
    cfg.rotatePortrait = draft.rotatePortrait = changed.rotatePortrait;
    if (reload) album::reset();
    if (album::current.file.empty()) album::advance(true);
    if (!barWanted) { barWanted = true; placeBar(); }
    else resizeBar();
    schedulePortrait();
}
#include "updates.hpp"
void menu() {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 10, L"桌面便签与待办\tAlt+M");
    AppendMenuW(m, MF_STRING, 11, L"悬浮速记\tAlt+N");
    AppendMenuW(m, MF_STRING, 12, L"新建待办…");
    AppendMenuW(m, MF_STRING, 13, L"每日时间线");
    memo::appendTools(m);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    auto translation = CreatePopupMenu();
    AppendMenuW(translation, MF_STRING | (cfg.automatic ? MF_CHECKED : 0), 9, L"全局自动划词\tAlt+P");
    AppendMenuW(translation, MF_STRING, 1, L"翻译模型设置");
    AppendMenuW(translation, MF_STRING, 2, L"截图翻译\tAlt+S");
    AppendMenuW(translation, MF_STRING, 7, L"打开整图翻译或解读…");
    AppendMenuW(translation, MF_STRING, 3, L"关闭译窗\tAlt+X");
    AppendMenuW(m, MF_POPUP, UINT_PTR(translation), cfg.automatic ? L"翻译工具 · 自动划词已开" : L"翻译工具");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    auto frame = CreatePopupMenu();
    const wchar_t *sizes[] = {L"悬浮球", L"小相框", L"中相框", L"大相框", L"特大相框"};
    static_assert(size(sizes) == size(frameSizes));
    for (int i = 0; i < int(size(sizes)); ++i) {
        W label = W(sizes[i]) + L" · " + to_wstring(frameSizes[i]);
        AppendMenuW(frame, MF_STRING | (i == cfg.frame ? MF_CHECKED : 0), frameCommand + i, label.c_str());
    }
    AppendMenuW(frame, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(frame, MF_STRING | (cfg.album.empty() ? MF_CHECKED : 0), builtinCommand, L"使用内置图库");
    AppendMenuW(frame, MF_STRING | (!cfg.album.empty() ? MF_CHECKED : 0), folderCommand, L"选择本地相册文件夹…");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)frame, L"悬浮窗尺寸与相册");
    auto art = CreatePopupMenu();
    AppendMenuW(art, MF_STRING | (cfg.rotatePortrait ? MF_CHECKED : 0), 18, L"自动轮播");
    AppendMenuW(art, MF_STRING | (cfg.reactPortrait ? MF_CHECKED : 0), 14, L"随便签状态切换（轮播悬浮球）");
    auto times = CreatePopupMenu();
    for (int i = 0; i < int(size(cycleSeconds)); ++i) {
        auto seconds = cycleSeconds[i];
        W text = seconds < 60 ? to_wstring(seconds) + L" 秒" : to_wstring(seconds / 60) + L" 分钟";
        AppendMenuW(times, MF_STRING | (cfg.interval == i ? MF_CHECKED : 0), intervalCommand + i, text.c_str());
    }
    AppendMenuW(art, MF_POPUP, (UINT_PTR)times, L"轮播间隔");
    AppendMenuW(art, MF_STRING, 19, L"下一张");
    AppendMenuW(art, MF_SEPARATOR, 0, nullptr);
    auto hd = CreatePopupMenu(), classics = CreatePopupMenu();
    for (int i = 0; i < portraitCount; ++i)
        AppendMenuW(i < smallPortraitCount ? classics : hd, MF_STRING | (cfg.portrait == i ? MF_CHECKED : 0),
                    20 + i, portraitNames[i]);
    AppendMenuW(art, MF_POPUP, (UINT_PTR)hd, L"高清画廊 · 固定一张");
    AppendMenuW(art, MF_POPUP, (UINT_PTR)classics, L"经典头像 · 固定一张");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)art, L"轮播与头像");
    AppendMenuW(m, MF_STRING | (cfg.motion ? MF_CHECKED : 0), 8, L"窗口、光环与对话动效");
    AppendMenuW(m, MF_STRING, 5, barWanted ? L"隐藏悬浮窗" : L"显示悬浮窗");
    AppendMenuW(m, MF_STRING, 6, L"移回屏幕右下方");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    updates::append(m);
    AppendMenuW(m, MF_STRING, 4, L"退出零语");
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(mainWin);
    int choice = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, mainWin, nullptr);
    DestroyMenu(m);
    if (updates::handle(choice)) return;
    if (choice >= memo::Focus && choice <= memo::OpenBackups) { memo::toolCommand(choice); return; }
    if (choice == 10) memo::showBoard();
    if (choice == 11) memo::quickNote();
    if (choice == 12) memo::compose(true);
    if (choice == 13) memo::showBoard(true);
    if (choice == 14) {
        auto changed = cfg;
        changed.reactPortrait = !cfg.reactPortrait;
        try {
            save(changed);
            cfg.reactPortrait = draft.reactPortrait = changed.reactPortrait;
            memo::redrawFaces();
        } catch (...) {
            tip(L"无法保存状态头像设置。");
        }
        return;
    }
    if (choice == 9)
        toggleGlobal();
    if (choice == 8) {
        auto changed = cfg;
        changed.motion = !cfg.motion;
        try {
            save(changed);
            cfg.motion = draft.motion = changed.motion;
            syncMotion();
            hud::schedule();
            InvalidateRect(bar, nullptr, FALSE);
        } catch (...) {
            tip(L"无法保存动效设置。");
        }
        return;
    }
    if (choice >= frameCommand && choice <= builtinCommand) {
        frameOption(choice);
        return;
    }
    if (choice == 18) {
        switchPortrait(cfg.portrait, !cfg.rotatePortrait, true);
        return;
    }
    if (choice == 19) {
        album::advance(true);
        switchPortrait(nextPortrait(), cfg.rotatePortrait, true);
        return;
    }
    if (choice >= 20 && choice < 20 + portraitCount) {
        switchPortrait(choice - 20, false, true);
        return;
    }
    if (choice == 5 || choice == 6) {
        barWanted = choice == 6 || !barWanted;
        if (barWanted)
            placeBar();
        else
            ShowWindow(bar, SW_HIDE);
    }
    if (choice == 7)
        choosePicture();
    if (choice == 1)
        editSettings();
    if (choice == 2)
        beginShot();
    if (choice == 3)
        closeCard();
    if (choice == 4 && memo::canExit())
        PostQuitMessage(0);
}
LRESULT CALLBACK mainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == restarted && restarted) {
        registerTray();
        return 0;
    }
    switch (m) {
    case updates::finished:
        updates::complete();return 0;
    case album::ready:
        album::accept(w, l);
        return 0;
    case WM_SETTINGCHANGE:
        hud::schedule();
        InvalidateRect(bar, nullptr, FALSE);
        if (IsWindowVisible(card))
            syncMotion();
        return 0;
    case TRAY:
        if (l == WM_LBUTTONDBLCLK)
            memo::showBoard();
        if (l == WM_RBUTTONUP)
            menu();
        return 0;
    case WM_CLOSE:
        if (memo::canExit()) PostQuitMessage(0);
        return 0;
    case WM_HOTKEY: {
        if (choosingFile)
            return 0;
        if (IsWindowVisible(overlay)) {
            finishShot(false);
            return 0;
        }
        POINT p;
        GetCursorPos(&p);
        auto src = GetForegroundWindow();
        if (w == 1)
            acquire(src, p, true);
        if (w == 2)
            beginShot();
        if (w == 3)
            toggleGlobal();
        if (w == 4)
            closeCard();
        if (w == 5)
            memo::showBoard();
        if (w == 6)
            memo::quickNote();
        return 0;
    }
    case DISMISS:
        dismiss();
        return 0;
    case WM_APP + 6:
        pendingSrc = (HWND)w;
        endPt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        pendingId = serial;
        SetTimer(h, 1, 140, nullptr);
        return 0;
    case WM_TIMER:
        if (w == portraitTimer) {
            if (cfg.rotatePortrait) {
                if (barWanted) album::advance();
                switchPortrait(nextPortrait(), true, false);
            }
            return 0;
        }
        if (w == 11) {
            KillTimer(h, 11);
            if (selecting) {
                selecting = false;
                ++selectionEpoch;
                if (state != State::Sending)
                    reportState(State::Failed, L"取词超时，请重新选取或截图", lastPath);
            }
            return 0;
        }
        if (w == 1 || w == 2) {
            KillTimer(h, w);
            if (pendingId == serial && pendingSrc && pendingSrc == GetForegroundWindow())
                acquire(pendingSrc, endPt, w == 2);
        }
        return 0;
    case SELECTED: {
        unique_ptr<Job> j((Job *)l);
        if (w != selectionEpoch)
            return 0;
        selecting = false;
        KillTimer(h, 11);
        if (!current(*j) || (!j->manual && !cfg.allows(j->path))) {
            if (state == State::Reading)
                reportState(State::Ready);
            return 0;
        }
        if (!j->manual && state == State::Sending && j->issue != CaptureIssue::Changed &&
            (j->text.empty() || sensitiveSelection(j->text) || sensitiveSelection(j->context) ||
             language(j->text) != Foreign))
            return 0;
        if (j->text.empty()) {
            auto msg = issueLabel(j->issue);
            if (quietSelection(*j)) {
                reportState(State::Skipped, msg, j->path);
                return 0;
            }
            if (j->manual || j->issue == CaptureIssue::Changed)
                notice(j->pt,
                       j->issue == CaptureIssue::Clipboard
                           ? L"我没能直接读到选文。为保留剪贴板内容，已跳过模拟复制。可先复制选文再按 "
                             L"Alt+Q，或按 Alt+S 截图。"
                           : msg + L"。可按 Alt+S 框选区域。",
                       msg);
            else
                reportState(State::Failed, msg, j->path);
            return 0;
        }
        if (!j->manual && (sensitiveSelection(j->text) || sensitiveSelection(j->context))) {
            reportState(State::Skipped, L"疑似密钥，已跳过", j->path);
            return 0;
        }
        if (!j->manual && language(j->text) != Foreign) {
            reportState(State::Skipped, L"中文或无文字，已跳过", j->path);
            return 0;
        }
        KillTimer(h, 1);
        j->id = ++serial;
        request(std::move(*j));
        return 0;
    }
    case pictureReady: {
        unique_ptr<W> img((W *)l);
        if (w != serial || active.id != w)
            return 0;
        if (img->empty()) {
            notice(active.pt, L"无法读取这张图。请使用单张 PNG、JPEG、BMP 或 TIFF，超大图片请先裁剪。");
            return 0;
        }
        Job j = std::move(active);
        j.image = std::move(*img);
        j.manual = true;
        request(std::move(j));
        return 0;
    }
    case RESULT: {
        unique_ptr<Reply> r((Reply *)l);
        if (r->id == serial && r->id == active.id) {
            output = std::move(r->text);
            pendingReply = !r->final;
            if (phase == Phase::Waiting || (r->final && !r->ok))
                present(r->final && !r->ok ? Phase::Notice : Phase::Answer);
            if (r->final) {
                if (r->ok)
                    savedViews[active.view()] = output;
                reportState(r->ok ? State::Done : State::Failed, r->ok ? L"" : hud::reason(r->fault),
                            active.path, r->fault);
            }
            if (!IsWindowVisible(overlay))
                fitCard();
        }
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
HWND window(const wchar_t *name, WNDPROC proc, DWORD ex, DWORD style) {
    WNDCLASSW wc{};
    wc.lpszClassName = name;
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, proc == overlayProc ? IDC_CROSS : IDC_ARROW);
    wc.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
    if (proc == settingsProc)
        wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    RegisterClassW(&wc);
    return CreateWindowExW(ex, name, L"零语 · REIsaid", style, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance,
                           nullptr);
}

#include "preview.hpp"
#include "checks.hpp"
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmd, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    W args = trim(cmd);
#ifdef REISAID_INSTALLER_TEST
    // The restored fixture must not contact the user's running Memo instance.
    if (args == L"--update-failed") {
        ofstream("rolled-back.txt") << "OK";
        return 0;
    }
#endif
    bool test = args.starts_with(L"--test");
    if (!test) {
        HANDLE instance = CreateMutexW(nullptr, FALSE, L"Local\\REIsaid.Memo.v1");
        if (!instance || GetLastError() == ERROR_ALREADY_EXISTS) {
            if (args != L"--startup") PostMessageW(FindWindowW(L"REIsaid.Memo.Main", nullptr), TRAY, 1, WM_LBUTTONDBLCLK);
            return 0;
        }
    }
    wchar_t dir[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, dir))) return 1;
    home = fs::path(dir) / L"REIsaid-Memo";
    if (!test)
        try {
            cfg = readConfig();
        } catch (...) {
            cfg.automatic = false;
            MessageBoxW(nullptr, L"设置读取失败，请检查配置文件。", L"零语 · REIsaid", MB_ICONWARNING);
        }
    tray.hIcon = trayIcon(1);
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf())) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   (IUnknown **)fonts.GetAddressOf())))
        return 2;
    mainWin = window(L"REIsaid.Memo.Main", mainProc, WS_EX_TOOLWINDOW, WS_POPUP);
    card = window(L"REIsaid.Card", cardProc, WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, WS_POPUP);
    bar = window(L"REIsaid.Bar", barProc, WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, WS_POPUP);
    settings = window(L"REIsaid.Settings", settingsProc, 0,
                      WS_CLIPCHILDREN | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX);
    overlay =
        window(L"REIsaid.Shot", overlayProc, WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW, WS_POPUP);
    if (!mainWin || !settings || !overlay || !card || !bar)
        return 3;

    SetLayeredWindowAttributes(overlay, RGB(255, 0, 255), 90, LWA_COLORKEY | LWA_ALPHA);
    if (args.starts_with(L"--testbench ")) {
        // Exercise only synthetic input, with no user settings or clipboard access.
        auto port = args.substr(12);
        if (port.empty() || port.find_first_not_of(L"0123456789") != W::npos)
            return 8;
        cfg.url = L"http://127.0.0.1:" + port + L"/v1";
        cfg.model = L"text-test";
        cfg.vision = L"vision-test";
        cfg.key = L"test-key";
        ofstream report("bench.log");
        HDC dc = GetDC(nullptr);
        auto bmp = CreateCompatibleBitmap(dc, 1280, 720);
        auto mem = CreateCompatibleDC(dc);
        auto old = SelectObject(mem, bmp);
        PatBlt(mem, 0, 0, 1280, 720, WHITENESS);
        SelectObject(mem, old);
        DeleteDC(mem);
        ReleaseDC(nullptr, dc);
        SetWindowPos(card, nullptr, 0, 0, cardWidth, cardHeight, SWP_NOACTIVATE | SWP_NOZORDER);
        for (int i = 0; i < 35; i++) {
            Job j;
            j.id = ++serial;
            j.text = L"expression";
            if (i >= 30)
                j.image = wide(png(bmp));
            auto answer = translate(j, cfg);
            if (answer != (i < 30 ? L"选区" : L"图像"))
                return 9;
            output = answer;
            active = j;
            paintCard(card);
            if (!target)
                return 10;
            closeCard();
        }
        DeleteObject(bmp);
        cfg = {};
        hook = SetWindowsHookExW(WH_MOUSE_LL, mouseEvent, GetModuleHandleW(nullptr), 0);
        if (!hook)
            return 11;
        report << "ready" << endl;
        report.close();
        SetTimer(mainWin, 99, 330000, nullptr);
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (msg.message == WM_TIMER && msg.wParam == 99)
                break;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        UnhookWindowsHookEx(hook);
        return 0;
    }
    if (args == L"--testupdate" || args==L"--testupdate-page") return updates::probe(args==L"--testupdate-page");
#ifdef REISAID_INSTALLER_TEST
    // Compile only for the isolated installer integration fixture.
    if(args.starts_with(L"--testinstall-")){
        try {
            ifstream f("fixture.zip",ios::binary);
            string data(istreambuf_iterator<char>(f),{});
            updates::Release r{"memo-v6.1.1",updates::checksum(data),6001001,data.size()};
            if(args==L"--testinstall-bad") r.sha=string(64,'0');
            auto staged=updates::prepare(r,data);
            if(args==L"--testinstall-accept" && !staged.signal(L"install"))return 2;
            staged.release(args==L"--testinstall-cancel");
            return 0;
        }catch(...){return 3;}
    }
#endif
    if (args == L"--testpreview") {
        preview();
        return 0;
    }
    if (test)
        return checks(args);
    if (!memo::start(args == L"--startup")) return 4;
    reportState(State::Ready);
    DragAcceptFiles(bar, TRUE);
    placeBar();
    memo::checkDue();
    restarted = RegisterWindowMessageW(L"TaskbarCreated");
    registerTray();
    schedulePortrait();
    if(memo::book.checkUpdates) updates::start(true);
    hook = SetWindowsHookExW(WH_MOUSE_LL, mouseEvent, GetModuleHandleW(nullptr), 0);
    W unavailable;
    for (int i = 0; i < 6; i++) {
        auto key = L"QSPXMN"[i];
        if (!RegisterHotKey(mainWin, i + 1, MOD_ALT | MOD_NOREPEAT, key))
            unavailable += W(L" Alt+") + key;
    }
    SetPropW(bar, L"REIsaid.HotkeysOK", (HANDLE)(INT_PTR)(unavailable.empty() ? 1 : 2));
    SetPropW(bar, L"REIsaid.HookOK", (HANDLE)(INT_PTR)(hook ? 1 : 2));
    if (!unavailable.empty())
        tip(L"快捷键冲突，当前不可用：" + unavailable);
    if (!hook)
        tip(L"自动划词监听不可用，请使用快捷键。");
    album::advance(true);
    if (args == L"--update-failed") tip(L"更新未完成，已重新打开原版本。");
    if (args == L"--settings")
        editSettings();
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (memo::key(msg)) continue;
        if (IsWindowVisible(settings) && IsDialogMessageW(settings, &msg))
            continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    UnhookWindowsHookEx(hook);
    Shell_NotifyIconW(NIM_DELETE, &tray);
    for (int i = 1; i <= 6; i++)
        UnregisterHotKey(mainWin, i);
    ExitProcess(0);
}
