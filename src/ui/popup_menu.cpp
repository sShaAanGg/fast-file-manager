#include "ui/popup_menu.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>

#include "ui/control.h"
#include "ui/d2d.h"
#include "ui/theme.h"

namespace {

const wchar_t kClassName[] = L"FfmPopupMenu";
constexpr float kPad = 4.0f;       // DIPs around the items
constexpr float kItemH = 30.0f;
constexpr float kSeparatorH = 9.0f;
constexpr float kTextPadX = 14.0f;
constexpr float kMinWidth = 140.0f;
constexpr float kFontDip = 12.0f;

IDWriteTextFormat* g_text = nullptr;

struct Menu {
    D2DSurface surface;
    std::vector<MenuCommand> items;
    int hover = -1;           // index into items
    int result = 0;           // command id chosen, 0 if dismissed
    bool done = false;
};

float item_height(const MenuCommand& c) { return c.separator ? kSeparatorH : kItemH; }
bool choosable(const MenuCommand& c) { return !c.separator && c.enabled; }

// The next choosable item after `from` in direction `dir` (wrapping), or -1 if there is none.
int next_choosable(const Menu* m, int from, int dir) {
    const int n = (int)m->items.size();
    for (int k = 1; k <= n; k++) {
        const int i = ((from < 0 ? (dir > 0 ? -1 : 0) : from) + dir * k + 2 * n) % n;
        if (choosable(m->items[i])) return i;
    }
    return -1;
}

Menu* from_hwnd(HWND hwnd) { return (Menu*)GetWindowLongPtrW(hwnd, GWLP_USERDATA); }

// Choosable item at a client point (pixels), or -1 (separators and disabled items aren't hit).
int hit_test(const Menu* m, POINT pt) {
    D2D1_SIZE_F size = surface_size_dip(m->surface);
    float x = surface_dip(m->surface, pt.x), y = surface_dip(m->surface, pt.y) - kPad;
    if (x < 0 || x >= size.width || y < 0) return -1;
    for (size_t i = 0; i < m->items.size(); i++) {
        const float h = item_height(m->items[i]);
        if (y < h) return choosable(m->items[i]) ? (int)i : -1;
        y -= h;
    }
    return -1;
}

void paint(Menu* m) {
    D2DSurface& s = m->surface;
    if (!surface_begin(s)) return;
    const Palette& t = theme();
    D2D1_SIZE_F size = surface_size_dip(s);
    s.rt->Clear(d2d_color(t.edit_bg));
    float y = kPad;
    for (size_t i = 0; i < m->items.size(); i++) {
        const MenuCommand& c = m->items[i];
        const float h = item_height(c);
        if (c.separator) {
            surface_fill(s, D2D1::RectF(kPad + 6, y + h / 2 - 0.5f, size.width - kPad - 6, y + h / 2 + 0.5f), t.separator);
        } else {
            const bool hovered = m->hover == (int)i;
            if (hovered) surface_fill_rounded(s, D2D1::RectF(kPad, y, size.width - kPad, y + h), 4.0f, t.button_hover_bg);
            const uint32_t color = !c.enabled ? t.button_glyph_disabled : (hovered && t.high_contrast ? t.hover_text : t.text);
            surface_text(s, c.label, g_text, D2D1::RectF(kTextPadX, y, size.width - kTextPadX, y + h), color);
        }
        y += h;
    }
    surface_end(s);
}

void finish(Menu* m, int result) {
    m->result = result;
    m->done = true;
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Menu* m = from_hwnd(hwnd);
    switch (msg) {
    case WM_NCCREATE:
        m = (Menu*)((CREATESTRUCTW*)lp)->lpCreateParams;
        surface_init(m->surface, hwnd);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)m);
        break;
    case WM_NCDESTROY:
        if (m) surface_release(m->surface);   // `m` itself lives on popup_menu_show's stack
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        break;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;   // keep the main window active (its title bar stays highlighted)
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        paint(m);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int i = hit_test(m, POINT{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
        if (i != m->hover) {
            m->hover = i;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN: {   // with the capture we also get clicks outside the menu: dismiss
        RECT rc;
        GetClientRect(hwnd, &rc);
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (!PtInRect(&rc, pt)) finish(m, 0);
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        int i = hit_test(m, POINT{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
        if (i >= 0) finish(m, m->items[i].id);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (!m->done) finish(m, 0);   // something else took the mouse (e.g. Alt+Tab)
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int popup_menu_show(HWND owner, POINT screen_pt, const std::vector<MenuCommand>& items) {
    if (items.empty() || !d2d_init()) return 0;
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(owner, GWLP_HINSTANCE);
    if (!g_text && !(g_text = d2d_text_format(kFontDip, DWRITE_TEXT_ALIGNMENT_LEADING, true))) return 0;
    if (!control_register_class(inst, kClassName, wnd_proc, CS_DROPSHADOW)) return 0;

    // Size: the widest item, measured with DirectWrite.
    float width = kMinWidth, height = 2 * kPad;
    for (const MenuCommand& c : items) {
        height += item_height(c);
        if (c.separator) continue;
        const std::wstring& s = c.label;
        IDWriteTextLayout* layout = nullptr;
        if (SUCCEEDED(dwrite_factory()->CreateTextLayout(s.c_str(), (UINT32)s.size(), g_text, 2000, kItemH, &layout))) {
            DWRITE_TEXT_METRICS tm;
            layout->GetMetrics(&tm);
            width = std::max(width, tm.widthIncludingTrailingWhitespace + 2 * kTextPadX);
            layout->Release();
        }
    }
    const UINT dpi = GetDpiForWindow(owner);
    int w = MulDiv((int)width, dpi, 96), h = MulDiv((int)height, dpi, 96);

    // Keep it on the monitor's work area.
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromPoint(screen_pt, MONITOR_DEFAULTTONEAREST), &mi);
    int x = std::min((int)screen_pt.x, (int)mi.rcWork.right - w);
    int y = (screen_pt.y + h <= mi.rcWork.bottom) ? (int)screen_pt.y : (int)screen_pt.y - h;
    x = std::max(x, (int)mi.rcWork.left);
    y = std::max(y, (int)mi.rcWork.top);

    Menu menu;
    menu.items = items;
    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kClassName, L"", WS_POPUP,
                                x, y, w, h, owner, nullptr, inst, &menu);
    if (!hwnd) return 0;
    DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUNDSMALL;   // Windows 11 rounded corners
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    SetCapture(hwnd);

    // Modal loop: keyboard goes to the focused window, so handle menu keys here.
    MSG msg;
    while (!menu.done) {
        if (GetMessageW(&msg, nullptr, 0, 0) <= 0) {
            PostQuitMessage((int)msg.wParam);   // let the main loop see WM_QUIT too
            break;
        }
        if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
            switch (msg.wParam) {
            case VK_ESCAPE: case VK_MENU: finish(&menu, 0); break;
            case VK_UP:     menu.hover = next_choosable(&menu, menu.hover, -1); InvalidateRect(hwnd, nullptr, FALSE); break;
            case VK_DOWN:   menu.hover = next_choosable(&menu, menu.hover, 1); InvalidateRect(hwnd, nullptr, FALSE); break;
            case VK_RETURN: case VK_SPACE:
                if (menu.hover >= 0) finish(&menu, menu.items[menu.hover].id);
                break;
            }
            continue;   // menu keys never reach the window underneath
        }
        if (msg.message == WM_CHAR || msg.message == WM_SYSCHAR) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        if (msg.message == WM_ACTIVATEAPP && !msg.wParam) finish(&menu, 0);
    }
    menu.done = true;   // so WM_CAPTURECHANGED below doesn't overwrite the result
    if (GetCapture() == hwnd) ReleaseCapture();
    DestroyWindow(hwnd);
    return menu.result;
}
