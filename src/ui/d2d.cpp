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

IDWriteTextFormat* d2d_text_format(float size_dip, DWRITE_TEXT_ALIGNMENT align, bool one_line) {
    if (!g_dwrite) return nullptr;
    IDWriteTextFormat* f = nullptr;
    if (FAILED(g_dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                          DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                          size_dip, L"", &f)))
        return nullptr;
    f->SetTextAlignment(align);
    if (one_line) {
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
