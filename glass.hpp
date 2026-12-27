#pragma once
ComPtr<ID2D1Factory> factory;
ComPtr<IDWriteFactory> fonts;
using namespace D2D1;
constexpr unsigned outline = 0x091936, blue = 0x164893, navy = 0x102e66, ice = 0x96dcff, signal = 0xff534b,
                   paper = 0xf2f8ff, soft = 0xc9e4ff, surface = 0x315b91, well = 0x39669b,
                   border = 0x749cca, hint = 0xcee7ff, secondary = 0x244c80;
ComPtr<IWICBitmap> decodeResource(int resourceId) {
    ComPtr<IWICBitmap> pixels;
    auto mod = GetModuleHandleW(nullptr);
    auto resource = FindResourceW(mod, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    if (!resource)
        return nullptr;
    auto bytes = (BYTE *)LockResource(LoadResource(mod, resource));
    DWORD len = SizeofResource(mod, resource);
    ComPtr<IWICImagingFactory> f;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converted;
    if (!bytes || !len ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) ||
        FAILED(f->CreateStream(&stream)) || FAILED(stream->InitializeFromMemory(bytes, len)) ||
        FAILED(f->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) ||
        FAILED(f->CreateFormatConverter(&converted)) ||
        FAILED(converted->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                     nullptr, 0, WICBitmapPaletteTypeCustom)) ||
        FAILED(f->CreateBitmapFromSource(converted.Get(), WICBitmapCacheOnLoad, &pixels)))
        return nullptr;
    pixels->SetResolution(96, 96);
    return pixels;
}
IWICBitmap *portraitPixels(int i) {
    static ComPtr<IWICBitmap> cache[portraitCount];
    if (i < 0 || i >= portraitCount) return nullptr;
    if (!cache[i]) cache[i] = decodeResource(101 + i);
    return cache[i].Get();
}
IWICBitmap *galleryPixels(int i) {
    // Hold only the visible large print, not the entire gallery.
    static ComPtr<IWICBitmap> current;
    static int last = -1;
    if (i < smallPortraitCount || i >= portraitCount) return portraitPixels(i);
    if (last != i) {
        current = decodeResource(201 + i - smallPortraitCount);
        last = i;
    }
    return current ? current.Get() : portraitPixels(i);
}
struct Glass {
    ID2D1RenderTarget *d;
    ComPtr<ID2D1SolidColorBrush> pen;
    Glass(ID2D1RenderTarget *t) : d(t) { d->CreateSolidColorBrush(ColorF(0), &pen); }
    void stroke(float x, float y, float u, float v, unsigned c, float weight = 1) {
        pen->SetColor(ColorF(c));
        d->DrawLine(Point2F(x, y), Point2F(u, v), pen.Get(), weight);
    }
    void box(float x, float y, float w, float h, float r, unsigned c, float alpha = 1, unsigned edge = 0) {
        auto b = RoundedRect(RectF(x, y, x + w, y + h), r, r);
        pen->SetColor(ColorF(c, alpha));
        d->FillRoundedRectangle(b, pen.Get());
        if (edge) {
            pen->SetColor(ColorF(edge, .93f));
            d->DrawRoundedRectangle(b, pen.Get());
        }
    }
    void cel(float x, float y, float w, float h, float r, unsigned fill, float shadow = 2,
             float weight = 1.7f) {
        if (shadow)
            box(x + shadow * .7f, y + shadow, w, h, r, outline);
        box(x, y, w, h, r, fill);
        pen->SetColor(ColorF(outline));
        d->DrawRoundedRectangle(RoundedRect(RectF(x, y, x + w, y + h), r, r), pen.Get(), weight);
    }
    void dot(float x, float y, float rx, float ry, unsigned fill, float edge = 0) {
        auto shape = Ellipse(Point2F(x, y), rx, ry);
        pen->SetColor(ColorF(fill));
        d->FillEllipse(shape, pen.Get());
        if (edge) {
            pen->SetColor(ColorF(outline));
            d->DrawEllipse(shape, pen.Get(), edge);
        }
    }
    void poly(initializer_list<D2D1_POINT_2F> p, unsigned fill, float edge = 0) {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink)))
            return;
        sink->BeginFigure(*p.begin(), D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLines(p.begin() + 1, p.size() - 1);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if (FAILED(sink->Close()))
            return;
        pen->SetColor(ColorF(fill));
        d->FillGeometry(path.Get(), pen.Get());
        if (edge) {
            pen->SetColor(ColorF(outline));
            d->DrawGeometry(path.Get(), pen.Get(), edge);
        }
    }
    // Diagonal status marks and divider rails used across the blue panels.
    void rail(float x, float y, float len) {
        if (len < 22)
            return;
        stroke(x, y + 6, x + len - 21, y + 6, 0x78bbf2, 1);
        for (int i = 0; i < 3; ++i) {
            float a = x + len - 21 + 7 * i;
            poly({{a, y + 12}, {a + 4, y}, {a + 9, y}, {a + 5, y + 12}}, i == 2 ? signal : ice);
        }
    }
    void wash(float w, float h, bool = false) {
        d->Clear(ColorF(blue));
        poly({{0, h * .68f}, {w, h * .17f}, {w, h}, {0, h}}, navy);
        poly({{0, 0}, {w * .63f, 0}, {w * .52f, 61}, {0, 61}}, 0x1e58ad);
        rail(272, 26, 140);
    }
    void logo(float x, float y, float s, bool hot = false, unsigned accent = ice, int portrait = cfg.portrait) {
        float radius = s * .5f, cx = x + radius, cy = y + radius;
        dot(cx, cy, radius, radius, outline);
        dot(cx, cy, s * .481f, s * .481f, hot ? 0xffffff : accent);
        dot(cx, cy, s * .453f, s * .453f, outline);
        auto pixels = portraitPixels(portrait);
        ComPtr<ID2D1Bitmap> bitmap;
        ComPtr<ID2D1BitmapBrush> brush;
        if (!pixels || FAILED(d->CreateBitmapFromWicBitmap(pixels, nullptr, &bitmap)) ||
            FAILED(d->CreateBitmapBrush(bitmap.Get(), &brush))) {
            text(L"00", x, y + s * .21f, s, s * .38f, ice, true, true);
            return;
        }
        float k = s * .88f / bitmap->GetSize().width;
        brush->SetTransform(Matrix3x2F::Scale(k, k) * Matrix3x2F::Translation(x + s * .06f, y + s * .06f));
        d->FillEllipse(Ellipse(Point2F(cx, cy), s * .44f, s * .44f), brush.Get());
    }
    const wchar_t *family = L"Microsoft YaHei UI";
    DWRITE_FONT_WEIGHT emphasis = DWRITE_FONT_WEIGHT_SEMI_BOLD;
    void text(const W &v, float x, float y, float w, float size, unsigned c, bool strong = false,
              bool center = false) {
        ComPtr<IDWriteTextFormat> f;
        if (FAILED(fonts->CreateTextFormat(family, nullptr,
                                           strong ? emphasis : DWRITE_FONT_WEIGHT_NORMAL,
                                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size,
                                           L"zh-CN", &f)))
            return;
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        if (center)
            f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        pen->SetColor(ColorF(c));
        d->DrawText(v.c_str(), v.size(), f.Get(), RectF(x, y, x + w, y + size * 1.65f), pen.Get(),
                    D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
};
template <class F> void glassDC(HDC dc, RECT rc, int dpi, F draw) {
    ComPtr<ID2D1DCRenderTarget> t;
    auto props = RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                        PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
    if (!factory || FAILED(factory->CreateDCRenderTarget(&props, &t)) || FAILED(t->BindDC(dc, &rc)))
        return;
    t->SetDpi(dpi, dpi);
    t->BeginDraw();
    Glass g(t.Get());
    if (g.pen)
        draw(g);
    t->EndDraw();
}
