#include "ui/button.h"

#include <windowsx.h>

#include "ui/d2d.h"
#include "ui/theme.h"

namespace {

const wchar_t kClassName[] = L"FfmButton";
constexpr float kGlyphDip = 14.0f;
constexpr float kRadius = 4.0f;

IDWriteTextFormat* g_icon_format = nullptr;   // shared by all buttons

struct Button {
    D2DSurface surface;
    wchar_t glyph = 0;
    wchar_t checked_glyph = 0;
    bool checked = false;
    bool hover = false;
    bool pressed = false;           // mouse button held down on us
    bool tracking_leave = false;
    bool focus_visible = false;     // show a focus ring (only after keyboard use, like Windows)
};

Button* from_hwnd(HWND hwnd) { return (Button*)GetWindowLongPtrW(hwnd, GWLP_USERDATA); }

void click(HWND hwnd) {
    SendMessageW(GetParent(hwnd), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hwnd), BN_CLICKED), (LPARAM)hwnd);
}

bool point_inside(HWND hwnd, POINT pt) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    return PtInRect(&rc, pt) != FALSE;
}

bool point_inside(HWND hwnd, LPARAM lp) {   // client coordinates from a mouse message
    return point_inside(hwnd, POINT{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
}

bool cursor_inside(HWND hwnd) {
    POINT pt;
    GetCursorPos(&pt);
    ScreenToClient(hwnd, &pt);
    return point_inside(hwnd, pt);
}

void paint(HWND hwnd, Button* b) {
    D2DSurface& s = b->surface;
    if (!surface_begin(s)) return;
    const Palette& t = theme();
    const bool enabled = IsWindowEnabled(hwnd) != FALSE;
    D2D1_SIZE_F size = surface_size_dip(s);
    D2D1_RECT_F r = D2D1::RectF(0, 0, size.width, size.height);

    s.rt->Clear(d2d_color(t.window_bg));
    // Grayscale smoothing for icons: ClearType's subpixel colors fringe thin strokes (e.g. the ↑ stem).
    s.rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    const bool active = enabled && (b->pressed || b->hover);
    if (active) surface_fill_rounded(s, r, kRadius, (b->pressed && b->hover) ? t.button_pressed_bg : t.button_hover_bg);

    uint32_t color = !enabled ? t.button_glyph_disabled : (active && t.high_contrast) ? t.hover_text : t.button_glyph;
    wchar_t glyph = b->glyph;
    if (b->checked && b->checked_glyph) {
        glyph = b->checked_glyph;
        if (enabled && !(active && t.high_contrast)) color = t.accent;
    }
    surface_text(s, std::wstring(1, glyph), g_icon_format, r, color);

    if (b->focus_visible && GetFocus() == hwnd) {
        s.brush->SetColor(d2d_color(t.focus_ring));
        s.rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(1, 1, size.width - 1, size.height - 1), kRadius, kRadius),
                                   s.brush, 1.5f);
    }
    surface_end(s);
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Button* b = from_hwnd(hwnd);
    switch (msg) {
    case WM_NCCREATE:
        b = new Button();
        surface_init(b->surface, hwnd);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)b);
        break;
    case WM_NCDESTROY:
        if (b) {
            surface_release(b->surface);
            delete b;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        }
        break;

    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        paint(hwnd, b);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        surface_resize(b->surface);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_DPICHANGED_AFTERPARENT:
        surface_dpi_changed(b->surface);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_ENABLE:
        if (!wp) b->hover = b->pressed = false;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_MOUSEMOVE:
        if (!b->tracking_leave) {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
            b->tracking_leave = TrackMouseEvent(&tme);
        }
        if (b->pressed) {                  // while pressed, hover = "release here would click"
            bool inside = point_inside(hwnd, lp);
            if (inside != b->hover) { b->hover = inside; InvalidateRect(hwnd, nullptr, FALSE); }
        } else if (!b->hover) {
            b->hover = true;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSELEAVE:
        b->tracking_leave = false;
        if (GetCapture() != hwnd) {
            b->hover = false;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        // Toolbar buttons don't take keyboard focus when clicked (like Explorer's).
        SetCapture(hwnd);
        b->pressed = true;
        b->hover = true;
        b->focus_visible = false;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP: {
        const bool fire = b->pressed && point_inside(hwnd, lp);
        b->pressed = false;
        if (GetCapture() == hwnd) ReleaseCapture();
        InvalidateRect(hwnd, nullptr, FALSE);
        if (fire) click(hwnd);
        return 0;
    }
    case WM_CAPTURECHANGED:
        b->pressed = false;
        b->hover = cursor_inside(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_GETDLGCODE:
        return DLGC_BUTTON;
    case WM_KEYDOWN:
        if (wp == VK_SPACE || wp == VK_RETURN) {
            b->focus_visible = true;
            click(hwnd);
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

HWND button_create(HWND parent, HINSTANCE inst, int control_id, wchar_t glyph, wchar_t checked_glyph) {
    static bool registered = false;
    if (!registered) {
        if (!d2d_init()) return nullptr;
        g_icon_format = d2d_icon_format(kGlyphDip);
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kClassName;
        if (!RegisterClassExW(&wc)) return nullptr;
        registered = true;
    }
    HWND hwnd = CreateWindowExW(0, kClassName, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, parent,
                                (HMENU)(INT_PTR)control_id, inst, nullptr);
    if (Button* b = hwnd ? from_hwnd(hwnd) : nullptr) {
        b->glyph = glyph;
        b->checked_glyph = checked_glyph;
    }
    return hwnd;
}

void button_set_checked(HWND hwnd, bool checked) {
    Button* b = from_hwnd(hwnd);
    if (!b || b->checked == checked) return;
    b->checked = checked;
    InvalidateRect(hwnd, nullptr, FALSE);
}
