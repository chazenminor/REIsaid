void preview() {
    setField(1, L"https://api.openai.com/v1");
    setField(2, L"demo-only");
    setField(3, L"text-model");
    setField(4, L"vision-model");
    setField(40, L"已获取 2 个模型，可下拉选择或手填");
    SendMessageW(field(6), CB_SETCURSEL, 4, 0);
    W p = L"C:\\Program Files\\Microsoft\\Edge\\Application\\msedge.exe";
    draft.apps[p] = {true, false, true};
    addPath(p);
    choose(0);
    auto capture = [](int w, int h, const char *file, auto draw) {
        HDC dc = GetDC(nullptr), mem = CreateCompatibleDC(dc);
        auto bmp = CreateCompatibleBitmap(dc, w, h);
        auto old = SelectObject(mem, bmp);
        PatBlt(mem, 0, 0, w, h, WHITENESS);
        draw(mem);
        SelectObject(mem, old);
        DeleteDC(mem);
        ReleaseDC(nullptr, dc);
        string base = png(bmp);
        DeleteObject(bmp);
        DWORD n = base.size();
        vector<BYTE> bytes(n);
        if (CryptStringToBinaryA(base.c_str(), base.size(), CRYPT_STRING_BASE64, bytes.data(), &n, nullptr,
                                 nullptr))
            ofstream(file, ios::binary).write((char *)bytes.data(), n);
    };
    constexpr int columns = 5, width = columns * 280, height = ((portraitCount + columns - 1) / columns) * 318;
    capture(width, height, "portraits.png", [](HDC dc) {
        glassDC(dc, {0, 0, width, height}, 192, [](Glass &g) {
            g.d->Clear(ColorF(navy));
            for (int i = 0; i < portraitCount; ++i) {
                cfg.portrait = i;
                float x = float(140 * (i % columns)), y = float(159 * (i / columns));
                g.logo(x + 15, y + 11, 110);
                g.text(portraitNames[i], x, y + 129, 140, 13, paper, true, true);
            }
            cfg.portrait = 0;
        });
    });
    capture(360, 360, "rei.png", [](HDC dc) {
        glassDC(dc, {0, 0, 360, 360}, 288, [](Glass &g) {
            g.d->Clear(ColorF(navy));
            g.logo(4, 4, 112);
        });
    });
    translationTools = true;
    capture(barW * 2, barH * 2, "toolbar.png",
            [](HDC dc) { glassDC(dc, {0, 0, barW * 2, barH * 2}, 192, [](Glass &g) { paintBar(g); }); });
    translationTools = false;
    int frameWidth = 12;
    for (auto s : frameSizes) frameWidth += s + 12;
    int frameHeight = frameSizes[size(frameSizes) - 1] + 24;
    capture(frameWidth * 2, frameHeight * 2, "frames.png", [=](HDC dc) {
        glassDC(dc, {0, 0, frameWidth * 2, frameHeight * 2}, 192, [=](Glass &g) {
            g.d->Clear(ColorF(navy));
            float x = 12;
            for (int i = 0; i < int(size(frameSizes)); ++i) {
                float s = float(frameSizes[i]);
                constexpr int picks[] = {0, 6, 13, 7, 5};
                static_assert(size(picks) == size(frameSizes));
                cfg.portrait = picks[i];
                g.d->SetTransform(Matrix3x2F::Translation(x, (frameHeight-s)/2));
                if (!i) hud::portrait(g, 0, 0, s, hud::now());
                else album::paint(g, 0, s, hud::now(), false);
                x += s + 12;
            }
            cfg.portrait = 0;
        });
    });
    RECT r;
    GetClientRect(settings, &r);
    SetWindowPos(settings, HWND_BOTTOM, -30000, -30000, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE | SWP_SHOWWINDOW);
    UpdateWindow(settings);
    capture(r.right, r.bottom, "settings.png", [](HDC dc) {
        SendMessageW(settings, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT | PRF_CHILDREN | PRF_ERASEBKGND);
        for (HWND child = GetWindow(settings, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
            if (!IsWindowVisible(child)) continue;
            RECT rc;
            GetWindowRect(child, &rc);
            MapWindowPoints(nullptr, settings, (POINT *)&rc, 2);
            int n = SaveDC(dc);
            SetViewportOrgEx(dc, rc.left, rc.top, nullptr);
            SendMessageW(child, WM_PRINT, (WPARAM)dc,
                         PRF_CLIENT | PRF_CHILDREN | PRF_NONCLIENT | PRF_ERASEBKGND);
            if (GetDlgCtrlID(child) >= 1 && GetDlgCtrlID(child) <= 2) {
                SendMessageW(child, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT);
            }
            RestoreDC(dc, n);
        }
    });
    scale = 1.5;
    cardWidth = 597;
    cardHeight = 345;
    active.id = 1;
    active.text = L"allosteric regulation";
    output = L"变构调节\n调节分子与蛋白质的变构位点结合，从而改变蛋白质的活性。";
    auto previewCard = [&](const char *name) {
        auto fit = desiredSize(1800, 1300);
        cardWidth = fit.cx;
        cardHeight = fit.cy;
        capture(cardWidth, cardHeight, name, [](HDC dc) {
            ComPtr<ID2D1DCRenderTarget> surface;
            auto props =
                RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                       PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
            RECT rc{0, 0, cardWidth, cardHeight};
            if (SUCCEEDED(factory->CreateDCRenderTarget(&props, &surface)) &&
                SUCCEEDED(surface->BindDC(dc, &rc))) {
                target = surface;
                paintCard(nullptr);
                target.Reset();
            }
        });
    };
    phase = Phase::Answer;
    previewCard("card.png");
    phase = Phase::Waiting;
    output = L"我在整理思路。";
    state = State::Sending;
    hud::motion = true;
    hud::started = GetTickCount64() - 780;
    previewCard("waiting.png");
    phase = Phase::Notice;
    state = State::Failed;
    fault = Fault::Network;
    hud::started = GetTickCount64() - 560;
    output = L"连接中断了。请检查网络后重新划选。";
    previewCard("notice.png");
    state = State::Ready;
    fault = Fault::None;
    phase = Phase::Answer;
    active.deep = true;
    output =
        L"你可以先看调节分子结合在哪里。它结合在蛋白质的一个位置，却改变了另一个位置的功能。这就是变构调节。"
        L"\n\n接着看图里的反应速率。它能告诉你活性是升高还是降低，但单凭这条曲线，还不能确定分子结合在哪里。";
    previewCard("analysis.png");
    active.deep = false;
    active.example = true;
    output = L"假设你在研究一种酶。加了一种小分子后，底物浓度没变，反应却变慢了。\n\n如果实验还表明，小分子结"
             L"合在活性位点之外，改变了酶的构象，进而降低催化活性，那就是变构抑制的一个例子。";
    previewCard("example.png");
    active.example = false;
    active.deep = true;
    output =
        LR"(你可以把标准差理解为，数据通常离平均值有多远。先算出平均值 \(\bar{x}\)，再看每个观测值 \(x_i\) 偏离了多少。
\[s=\sqrt{\frac{1}{n-1}\sum_{i=1}^{n}(x_i-\bar{x})^2}\]
为什么要平方？直接相加，正负偏差会互相抵消。平方后每一项都非负，最后开方，单位就和原数据一致了。

这里用的是样本标准差。用样本估计了均值，偏差的和就固定为零，所以只有 \(n-1\) 个偏差能独立变化。)";
    previewCard("formula.png");
    output = LR"(我们从定积分开始。把 \(x^2\) 的原函数代入上、下限，再相减。
\[\begin{aligned}\int_0^a x^2\,dx &= \left[\frac{x^3}{3}\right]_0^a \\ &= \frac{a^3}{3}-0\end{aligned}\]
再看一个分段函数和一个矩阵。
\[f(x)=\begin{cases}x^2 & x\geq 0\\-x & x<0\end{cases}\qquad A=\begin{pmatrix}1 & 2 \\ 3 & 4\end{pmatrix}\]
行内分式 \(\frac{a}{b}\) 和希腊字母 \(\alpha+\beta\) 与正文混排。)";
    previewCard("equations.png");
    {
        using namespace memo;
        book.note = L"周一 · 组会准备\r\n\r\n把图 2 的两组结果放在同一页。\r\n讨论前先确认原始数据的单位。";
        auto sampleTime = minute({2026, 12, 1, 28, 9, 12, 0, 0});
        book.tasks = {{L"整理组会提纲", sampleTime+3600}, {L"补充图注的出处"}, {L"预约会议室", 0, true}};
        book.tasks[1].createdDay = L"2026-12-27";
        record(book, L"新建", taskText(book.tasks[0]), "created", sampleTime);
        record(book, L"速记", L"把图 2 的两组结果放在同一页。", "saved", sampleTime+720);
        record(book, L"完成", L"预约会议室", "done", sampleTime+1740);
        record(book, L"对话", L"陪我一会儿。", "stay", sampleTime+1920);
        respond(book.journal.back().reply);
        if (!createWindows()) return;
        auto snapshot = [&](HWND h, const char *file) {
            int w = memo::scale(h, memo::extent(h).w), b = memo::scale(h,memo::extent(h).h);
            SetWindowPos(h, HWND_BOTTOM, -30000, -30000, w, b, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            UpdateWindow(h);
            capture(w, b, file, [h](HDC dc) { PrintWindow(h, dc, PW_CLIENTONLY); });
            ShowWindow(h, SW_HIDE);
        };
        syncBrief(sampleTime);
        respond(rei::say("carry"), memo::Reply::Carry);
        snapshot(board, "memo.png");
        book.panel={376,480}; book.noteShare=1000; layout(board); snapshot(board,"small.png");
        book.panel={620,710}; book.noteShare=510; layout(board); snapshot(board,"large.png");
        book.panel={408,600}; book.noteShare=390;
        setPage(true);
        loadDay(dayOf(sampleTime));
        snapshot(board, "timeline.png");
        searching=true;
        SendMessageW(item(Month),CB_ADDSTRING,0,LPARAM(L"全部月份"));
        SendMessageW(item(Month),CB_SETCURSEL,0,0);
        loadDay(dayOf(sampleTime)); snapshot(board,"archive.png");
        searching=false;
        reviewing = true;
        layout(board);
        loadDay(dayOf(sampleTime));
        snapshot(board,"review.png");
        setPage(false);
        setMode(false);
        SetWindowTextW(item(Input), L"会前把修改稿发给大家");
        snapshot(editor, "quick-note.png");
        setMode(true);
        setTime(schedule::shortcut(schedule::Tomorrow, time(nullptr)));
        SetWindowTextW(item(Repeat), repeatLabel({.hours = 3}).c_str());
        snapshot(editor,"repeat.png");
        schedule::show(true);
        snapshot(editor,"schedule.png");
        book.composer={376,374}; layout(editor);
        snapshot(editor,"schedule-small.png");
        SetWindowTextW(item(schedule::Hour),L"25");
        snapshot(editor,"schedule-error.png");
        book.composer={408,398}; layout(editor);
        schedule::show(false);
        ShowWindow(editor, SW_HIDE);
        for(HWND h:{board,editor}){
            surfaceOf(h).folded=true;layout(h);
            snapshot(h,h==board?"board-strip.png":"task-strip.png");
            if(h==editor){setMode(false);snapshot(h,"quick-strip.png");}
            surfaceOf(h).folded=false;layout(h);
        }
        ringing = 0;
        alertLine = rei::say("remind");
        record(book, L"提醒", taskText(book.tasks[0]), "remind", sampleTime+3600);
        book.journal.back().reply = alertLine;
        notes::writeNote(L"daily-example.md", journalMarkdown(book, dayOf(sampleTime)));
        snapshot(alert, "reminder.png");
        cfg.automatic = false;
        cfg.frame = 0;
        detail.clear();
        state = State::Ready;
        capture(barW * 2, barH * 2, "memo-ball.png", [](HDC dc) {
            glassDC(dc, {0, 0, barW * 2, barH * 2}, 192,
                    [](Glass &g) { paintBar(g, 0, true, true, L"", false); });
        });
    }
}
