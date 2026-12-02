#include "ui/file_list.h"

#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <windowsx.h>

#include <algorithm>
#include <climits>
#include <string>

#include "core/format.h"

namespace {

const wchar_t kClassName[] = L"FfmFileList";

// Layout in DIPs (device-independent pixels, 1/96 inch). Direct2D scales them to the
// monitor's DPI because the render target's DPI is set to the window's DPI.
constexpr float kHeaderH = 26.0f;
constexpr float kRowH    = 24.0f;
constexpr float kPadX    = 10.0f;
constexpr float kIcon    = 16.0f;
constexpr float kIconGap = 8.0f;
constexpr float kColGap  = 16.0f;
constexpr float kDateW   = 150.0f;
constexpr float kSizeW   = 90.0f;
constexpr float kFontDip = 12.0f;   // 9 pt

template <class T> void safe_release(T*& p) {
    if (p) { p->Release(); p = nullptr; }
}

// Device-independent resources, shared by all lists and created once.
struct Shared {
    ID2D1Factory* d2d = nullptr;
    IDWriteFactory* dwrite = nullptr;
    IDWriteTextFormat* text = nullptr;     // left-aligned, one line, "…" when too long
    IDWriteTextFormat* right = nullptr;    // same, right-aligned (size column)
    IDWriteTextFormat* message = nullptr;  // centered, wrapping ("Loading…", errors)
} g;

struct FileList {
    HWND hwnd = nullptr;
    const FolderModel* model = nullptr;

    // Device-dependent resources: recreated if the GPU device is lost.
    ID2D1HwndRenderTarget* rt = nullptr;
    ID2D1SolidColorBrush* brush = nullptr;

    UINT dpi = 96;
    int scroll = 0;          // DIPs from the top of the rows
    int hover = -1;          // row under the mouse, or -1
    bool tracking_leave = false;
};

FileList* from_hwnd(HWND hwnd) { return (FileList*)GetWindowLongPtrW(hwnd, GWLP_USERDATA); }

// --- Shared resources -----------------------------------------------------------

IDWriteTextFormat* make_format(DWRITE_TEXT_ALIGNMENT align, bool one_line) {
    IDWriteTextFormat* f = nullptr;
    if (FAILED(g.dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                          DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                          kFontDip, L"", &f)))
        return nullptr;
    f->SetTextAlignment(align);
    if (one_line) {
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DWRITE_TRIMMING trim = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        IDWriteInlineObject* ellipsis = nullptr;
        if (SUCCEEDED(g.dwrite->CreateEllipsisTrimmingSign(f, &ellipsis))) {
            f->SetTrimming(&trim, ellipsis);
            ellipsis->Release();   // the format keeps its own reference
        }
    }
    return f;
}

bool init_shared() {
    if (g.d2d) return true;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g.d2d))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&g.dwrite))))
        return false;
    g.text    = make_format(DWRITE_TEXT_ALIGNMENT_LEADING, true);
    g.right   = make_format(DWRITE_TEXT_ALIGNMENT_TRAILING, true);
    g.message = make_format(DWRITE_TEXT_ALIGNMENT_CENTER, false);
    return g.text && g.right && g.message;
}

// --- Geometry --------------------------------------------------------------------

float px_to_dip(const FileList* fl, int px) { return px * 96.0f / (float)fl->dpi; }

int view_height(const FileList* fl) {   // visible height of the rows area, DIPs
    RECT rc;
    GetClientRect(fl->hwnd, &rc);
    return std::max(0, (int)(px_to_dip(fl, rc.bottom) - kHeaderH));
}

bool rows_visible(const FileList* fl) {
    return fl->model && fl->model->state == FolderState::Loaded && !fl->model->show_loading;
}

int row_count(const FileList* fl) { return rows_visible(fl) ? (int)fl->model->entries.size() : 0; }

int content_height(const FileList* fl) { return row_count(fl) * (int)kRowH; }

int max_scroll(const FileList* fl) { return std::max(0, content_height(fl) - view_height(fl)); }

// Row under a client-area point (pixels), or -1.
int hit_test(const FileList* fl, int y_px) {
    float y = px_to_dip(fl, y_px);
    if (y < kHeaderH) return -1;
    int row = (int)((y - kHeaderH + fl->scroll) / kRowH);
    return (row >= 0 && row < row_count(fl)) ? row : -1;
}

struct Columns {
    float icon_x, name_x, name_r, date_x, date_r, size_x, size_r;
};

Columns columns(float width) {
    Columns c;
    c.size_r = width - kPadX;
    c.size_x = c.size_r - kSizeW;
    c.date_r = c.size_x - kColGap;
    c.date_x = c.date_r - kDateW;
    c.icon_x = kPadX;
    c.name_x = c.icon_x + kIcon + kIconGap;
    c.name_r = c.date_x - kColGap;
    return c;
}

// --- Scrolling -------------------------------------------------------------------

void update_scrollbar(FileList* fl) {
    fl->scroll = std::clamp(fl->scroll, 0, max_scroll(fl));
    SCROLLINFO si = {};
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = std::max(0, content_height(fl) - 1);
    si.nPage = (UINT)view_height(fl);
    si.nPos = fl->scroll;
    SetScrollInfo(fl->hwnd, SB_VERT, &si, TRUE);   // hides itself when everything fits
}

void scroll_to(FileList* fl, int y) {
    y = std::clamp(y, 0, max_scroll(fl));
    if (y == fl->scroll) return;
    fl->scroll = y;
    update_scrollbar(fl);
    InvalidateRect(fl->hwnd, nullptr, FALSE);
}

// --- Drawing ---------------------------------------------------------------------

D2D1_COLOR_F sys_color(int index, float alpha = 1.0f) {
    COLORREF c = GetSysColor(index);
    return D2D1::ColorF(GetRValue(c) / 255.0f, GetGValue(c) / 255.0f, GetBValue(c) / 255.0f, alpha);
}

void discard_device_resources(FileList* fl) {
    safe_release(fl->brush);
    safe_release(fl->rt);
}

bool create_device_resources(FileList* fl) {
    if (fl->rt) return true;
    RECT rc;
    GetClientRect(fl->hwnd, &rc);
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), (float)fl->dpi, (float)fl->dpi);
    D2D1_HWND_RENDER_TARGET_PROPERTIES hprops =
        D2D1::HwndRenderTargetProperties(fl->hwnd, D2D1::SizeU(rc.right, rc.bottom));
    if (FAILED(g.d2d->CreateHwndRenderTarget(props, hprops, &fl->rt))) return false;
    if (FAILED(fl->rt->CreateSolidColorBrush(sys_color(COLOR_WINDOWTEXT), &fl->brush))) {
        discard_device_resources(fl);
        return false;
    }
    return true;
}

void draw_text(FileList* fl, const std::wstring& s, IDWriteTextFormat* format,
               float left, float top, float right, float bottom, D2D1_COLOR_F color) {
    if (right <= left || s.empty()) return;
    fl->brush->SetColor(color);
    fl->rt->DrawText(s.c_str(), (UINT32)s.size(), format, D2D1::RectF(left, top, right, bottom),
                     fl->brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void fill_rect(FileList* fl, D2D1_RECT_F r, D2D1_COLOR_F color) {
    fl->brush->SetColor(color);
    fl->rt->FillRectangle(r, fl->brush);
}

void draw_icon(FileList* fl, float x, float yc, bool dir, float alpha) {
    if (dir) {   // folder: a tab plus a body
        fl->brush->SetColor(D2D1::ColorF(0xE0A526, alpha));
        fl->rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, yc - 7, x + 7, yc - 3), 1, 1), fl->brush);
        fl->brush->SetColor(D2D1::ColorF(0xF4C447, alpha));
        fl->rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, yc - 5, x + kIcon, yc + 6), 1.5f, 1.5f), fl->brush);
    } else {     // file: a page with an outline
        D2D1_ROUNDED_RECT page = D2D1::RoundedRect(D2D1::RectF(x + 2.5f, yc - 7.5f, x + 13.5f, yc + 7.5f), 1, 1);
        fl->brush->SetColor(sys_color(COLOR_WINDOW, alpha));
        fl->rt->FillRoundedRectangle(page, fl->brush);
        fl->brush->SetColor(D2D1::ColorF(0x8A9099, alpha));
        fl->rt->DrawRoundedRectangle(page, fl->brush, 1.0f);
    }
}

void draw_message(FileList* fl, const std::wstring& text, float width) {
    draw_text(fl, text, g.message, kPadX, kHeaderH + 24, width - kPadX, kHeaderH + 200,
              sys_color(COLOR_GRAYTEXT));
}

void paint(FileList* fl) {
    if (!create_device_resources(fl)) return;
    ID2D1HwndRenderTarget* rt = fl->rt;
    rt->BeginDraw();
    rt->SetTransform(D2D1::Matrix3x2F::Identity());
    rt->Clear(sys_color(COLOR_WINDOW));

    D2D1_SIZE_F size = rt->GetSize();   // DIPs
    Columns col = columns(size.width);
    const D2D1_COLOR_F text_color = sys_color(COLOR_WINDOWTEXT);
    const D2D1_COLOR_F dim_color = sys_color(COLOR_GRAYTEXT);

    // Header (fixed; doesn't scroll).
    draw_text(fl, L"Name", g.text, col.icon_x, 0, col.name_r, kHeaderH, dim_color);
    draw_text(fl, L"Date modified", g.text, col.date_x, 0, col.date_r, kHeaderH, dim_color);
    draw_text(fl, L"Size", g.right, col.size_x, 0, col.size_r, kHeaderH, dim_color);
    fill_rect(fl, D2D1::RectF(0, kHeaderH - 1, size.width, kHeaderH), sys_color(COLOR_GRAYTEXT, 0.25f));

    rt->PushAxisAlignedClip(D2D1::RectF(0, kHeaderH, size.width, size.height), D2D1_ANTIALIAS_MODE_ALIASED);
    const FolderModel* m = fl->model;
    if (m && m->show_loading) {
        draw_message(fl, L"Loading…", size.width);
    } else if (m && m->state == FolderState::Error) {
        draw_message(fl, L"Can't open “" + m->error_path + L"”\n\n" + format_win32_error(m->error) +
                         L" (" + std::to_wstring(m->error) + L")", size.width);
    } else if (m && m->state == FolderState::Loaded && m->entries.empty()) {
        draw_message(fl, L"This folder is empty.", size.width);
    } else if (rows_visible(fl)) {
        const int n = (int)m->entries.size();
        int first = fl->scroll / (int)kRowH;
        float y = kHeaderH + first * kRowH - (float)fl->scroll;
        for (int i = first; i < n && y < size.height; i++, y += kRowH) {
            const FileEntry& e = m->entries[i];
            const bool dir = entry_is_dir(e);
            const bool hidden = (e.attrs & FILE_ATTRIBUTE_HIDDEN) != 0;

            if (i == fl->hover) fill_rect(fl, D2D1::RectF(0, y, size.width, y + kRowH), sys_color(COLOR_HIGHLIGHT, 0.12f));
            draw_icon(fl, col.icon_x, y + kRowH / 2, dir, hidden ? 0.5f : 1.0f);

            const D2D1_COLOR_F c = hidden ? dim_color : text_color;
            draw_text(fl, e.name, g.text, col.name_x, y, col.name_r, y + kRowH, c);
            draw_text(fl, format_filetime(e.mtime), g.text, col.date_x, y, col.date_r, y + kRowH, dim_color);
            if (!dir) draw_text(fl, format_size_kb(e.size), g.right, col.size_x, y, col.size_r, y + kRowH, dim_color);
        }
    }
    rt->PopAxisAlignedClip();

    if (rt->EndDraw() == D2DERR_RECREATE_TARGET) {   // GPU device lost: rebuild next paint
        discard_device_resources(fl);
        InvalidateRect(fl->hwnd, nullptr, FALSE);
    }
}

// --- Window procedure -------------------------------------------------------------

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    FileList* fl = from_hwnd(hwnd);
    switch (msg) {
    case WM_NCCREATE: {
        fl = new FileList();
        fl->hwnd = hwnd;
        fl->dpi = GetDpiForWindow(hwnd);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)fl);
        break;
    }
    case WM_NCDESTROY:
        if (fl) {
            discard_device_resources(fl);
            delete fl;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        }
        break;

    case WM_ERASEBKGND:
        return 1;   // we paint every pixel; skipping the erase avoids flicker
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        paint(fl);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        if (fl->rt) fl->rt->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
        update_scrollbar(fl);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_DPICHANGED_AFTERPARENT:
        fl->dpi = GetDpiForWindow(hwnd);
        if (fl->rt) fl->rt->SetDpi((float)fl->dpi, (float)fl->dpi);
        update_scrollbar(fl);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_SYSCOLORCHANGE:
    case WM_SETTINGCHANGE:
        InvalidateRect(hwnd, nullptr, FALSE);
        break;

    case WM_VSCROLL: {
        int y = fl->scroll;
        switch (LOWORD(wp)) {
        case SB_LINEUP:   y -= (int)kRowH; break;
        case SB_LINEDOWN: y += (int)kRowH; break;
        case SB_PAGEUP:   y -= view_height(fl); break;
        case SB_PAGEDOWN: y += view_height(fl); break;
        case SB_TOP:      y = 0; break;
        case SB_BOTTOM:   y = INT_MAX; break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION: {
            SCROLLINFO si = {};
            si.cbSize = sizeof(si);
            si.fMask = SIF_TRACKPOS;   // 32-bit position (the HIWORD of wParam is only 16-bit)
            GetScrollInfo(hwnd, SB_VERT, &si);
            y = si.nTrackPos;
            break;
        }
        }
        scroll_to(fl, y);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        UINT lines = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        int delta = GET_WHEEL_DELTA_WPARAM(wp);   // 120 per notch; less on smooth-scrolling devices
        int step = (lines == WHEEL_PAGESCROLL) ? view_height(fl) : (int)(lines * kRowH);
        scroll_to(fl, fl->scroll - delta * step / WHEEL_DELTA);
        return 0;
    }

    case WM_MOUSEMOVE: {
        if (!fl->tracking_leave) {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
            fl->tracking_leave = TrackMouseEvent(&tme);
        }
        int row = hit_test(fl, GET_Y_LPARAM(lp));
        if (row != fl->hover) {
            fl->hover = row;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        fl->tracking_leave = false;
        if (fl->hover != -1) {
            fl->hover = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN:
        SetFocus(hwnd);
        return 0;
    case WM_LBUTTONDBLCLK: {
        int row = hit_test(fl, GET_Y_LPARAM(lp));
        if (row >= 0) SendMessageW(GetParent(hwnd), WM_FILELIST_ACTIVATE, (WPARAM)row, 0);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

HWND file_list_create(HWND parent, HINSTANCE inst, int control_id) {
    if (!init_shared()) return nullptr;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;   // deliver WM_LBUTTONDBLCLK
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kClassName;
        if (!RegisterClassExW(&wc)) return nullptr;
        registered = true;
    }
    return CreateWindowExW(0, kClassName, L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP,
                           0, 0, 0, 0, parent, (HMENU)(INT_PTR)control_id, inst, nullptr);
}

void file_list_set_model(HWND list, const FolderModel* model) {
    if (FileList* fl = from_hwnd(list)) {
        fl->model = model;
        file_list_model_changed(list, true);
    }
}

void file_list_model_changed(HWND list, bool reset_scroll) {
    FileList* fl = from_hwnd(list);
    if (!fl) return;
    if (reset_scroll) fl->scroll = 0;
    fl->hover = -1;
    update_scrollbar(fl);
    InvalidateRect(list, nullptr, FALSE);
}
