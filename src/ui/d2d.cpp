#include "ui/d2d.h"

static ID2D1Factory* g_d2d = nullptr;
static IDWriteFactory* g_dwrite = nullptr;

bool d2d_init() {
    if (g_d2d && g_dwrite) return true;
    if (!g_d2d && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_d2d))) return false;
    if (!g_dwrite && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                                reinterpret_cast<IUnknown**>(&g_dwrite))))
        return false;
    return true;
}

ID2D1Factory* d2d_factory() { return g_d2d; }
IDWriteFactory* dwrite_factory() { return g_dwrite; }

static IDWriteTextFormat* make_format(const wchar_t* family, float size_dip, DWRITE_TEXT_ALIGNMENT align) {
    IDWriteTextFormat* f = nullptr;
    if (!g_dwrite || FAILED(g_dwrite->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                                       DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                                       size_dip, L"", &f)))
        return nullptr;
    f->SetTextAlignment(align);
    return f;
}

IDWriteTextFormat* d2d_text_format(float size_dip, DWRITE_TEXT_ALIGNMENT align, bool one_line) {
    IDWriteTextFormat* f = make_format(L"Segoe UI", size_dip, align);
    if (f && one_line) {
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DWRITE_TRIMMING trim = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        IDWriteInlineObject* ellipsis = nullptr;
        if (SUCCEEDED(g_dwrite->CreateEllipsisTrimmingSign(f, &ellipsis))) {
            f->SetTrimming(&trim, ellipsis);
            ellipsis->Release();   // the format keeps its own reference
        }
    }
    return f;
}

static bool font_installed(const wchar_t* family) {
    IDWriteFontCollection* fonts = nullptr;
    if (!g_dwrite || FAILED(g_dwrite->GetSystemFontCollection(&fonts, FALSE))) return false;
    UINT32 index = 0;
    BOOL exists = FALSE;
    fonts->FindFamilyName(family, &index, &exists);
    fonts->Release();
    return exists;
}

IDWriteTextFormat* d2d_icon_format(float size_dip) {
    static const wchar_t* family = nullptr;
    if (!family) family = font_installed(L"Segoe Fluent Icons") ? L"Segoe Fluent Icons" : L"Segoe MDL2 Assets";
    IDWriteTextFormat* f = make_format(family, size_dip, DWRITE_TEXT_ALIGNMENT_CENTER);
    if (f) {
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    return f;
}

// --- D2DSurface ------------------------------------------------------------------

void surface_init(D2DSurface& s, HWND hwnd) {
    s.hwnd = hwnd;
    s.dpi = GetDpiForWindow(hwnd);
}

static void release_device(D2DSurface& s) {
    safe_release(s.brush);
    safe_release(s.rt);
}

bool surface_begin(D2DSurface& s) {
    if (!s.rt) {
        if (!d2d_init()) return false;
        RECT rc;
        GetClientRect(s.hwnd, &rc);
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), (float)s.dpi, (float)s.dpi);
        D2D1_HWND_RENDER_TARGET_PROPERTIES hprops =
            D2D1::HwndRenderTargetProperties(s.hwnd, D2D1::SizeU(rc.right, rc.bottom));
        if (FAILED(g_d2d->CreateHwndRenderTarget(props, hprops, &s.rt))) return false;
        if (FAILED(s.rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &s.brush))) {
            release_device(s);
            return false;
        }
    }
    s.rt->BeginDraw();
    s.rt->SetTransform(D2D1::Matrix3x2F::Identity());
    return true;
}

void surface_end(D2DSurface& s) {
    if (s.rt->EndDraw() == D2DERR_RECREATE_TARGET) {   // GPU device lost: rebuild on next paint
        release_device(s);
        InvalidateRect(s.hwnd, nullptr, FALSE);
    }
}

void surface_resize(D2DSurface& s) {
    if (!s.rt) return;
    RECT rc;
    GetClientRect(s.hwnd, &rc);
    s.rt->Resize(D2D1::SizeU(rc.right, rc.bottom));
}

void surface_dpi_changed(D2DSurface& s) {
    s.dpi = GetDpiForWindow(s.hwnd);
    if (s.rt) s.rt->SetDpi((float)s.dpi, (float)s.dpi);
}

void surface_release(D2DSurface& s) { release_device(s); }

D2D1_SIZE_F surface_size_dip(const D2DSurface& s) {
    RECT rc;
    GetClientRect(s.hwnd, &rc);
    return D2D1::SizeF(surface_dip(s, rc.right), surface_dip(s, rc.bottom));
}

void surface_fill(D2DSurface& s, D2D1_RECT_F r, uint32_t rgb, float alpha) {
    s.brush->SetColor(d2d_color(rgb, alpha));
    s.rt->FillRectangle(r, s.brush);
}

void surface_fill_rounded(D2DSurface& s, D2D1_RECT_F r, float radius, uint32_t rgb, float alpha) {
    s.brush->SetColor(d2d_color(rgb, alpha));
    s.rt->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), s.brush);
}

void surface_text(D2DSurface& s, const std::wstring& text, IDWriteTextFormat* format, D2D1_RECT_F r,
                  uint32_t rgb, float alpha) {
    if (r.right <= r.left || text.empty() || !format) return;
    s.brush->SetColor(d2d_color(rgb, alpha));
    s.rt->DrawText(text.c_str(), (UINT32)text.size(), format, r, s.brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
