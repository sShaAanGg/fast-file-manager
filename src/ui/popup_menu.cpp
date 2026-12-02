#include "ui/popup_menu.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>

#include "ui/d2d.h"
#include "ui/theme.h"

namespace {

const wchar_t kClassName[] = L"FfmPopupMenu";
constexpr float kPad = 4.0f;       // DIPs around the items
constexpr float kItemH = 30.0f;
constexpr float kTextPadX = 14.0f;
constexpr float kMinWidth = 140.0f;
constexpr float kFontDip = 12.0f;

IDWriteTextFormat* g_text = nullptr;

struct Menu {
    D2DSurface surface;
    std::vector<std::wstring> items;
    int hover = -1;
    int result = -1;
    bool done = false;
};

Menu* from_hwnd(HWND hwnd) { return (Menu*)GetWindowLongPtrW(hwnd, GWLP_USERDATA); }

// Item at a client point (pixels), or -1.
int hit_test(const Menu* m, POINT pt) {
    D2D1_SIZE_F size = surface_size_dip(m->surface);
    float x = surface_dip(m->surface, pt.x), y = surface_dip(m->surface, pt.y) - kPad;
    if (x < 0 || x >= size.width || y < 0) return -1;
    int i = (int)(y / kItemH);
    return i < (int)m->items.size() ? i : -1;
}

void paint(Menu* m) {
    D2DSurface& s = m->surface;
    if (!surface_begin(s)) return;
    const Palette& t = theme();
    D2D1_SIZE_F size = surface_size_dip(s);
    s.rt->Clear(d2d_color(t.edit_bg));
    for (size_t i = 0; i < m->items.size(); i++) {
        const float y = kPad + i * kItemH;
        const bool hovered = m->hover == (int)i;
        if (hovered) surface_fill_rounded(s, D2D1::RectF(kPad, y, size.width - kPad, y + kItemH), 4.0f, t.button_hover_bg);
        surface_text(s, m->items[i], g_text, D2D1::RectF(kTextPadX, y, size.width - kTextPadX, y + kItemH),
                     hovered && t.high_contrast ? t.hover_text : t.text);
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
        if (!PtInRect(&rc, pt)) finish(m, -1);
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        int i = hit_test(m, POINT{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
        if (i >= 0) finish(m, i);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (!m->done) finish(m, -1);   // something else took the mouse (e.g. Alt+Tab)
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int popup_menu_show(HWND owner, POINT screen_pt, const std::vector<std::wstring>& items) {
    if (items.empty() || !d2d_init()) return -1;
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(owner, GWLP_HINSTANCE);
    static bool registered = false;
    if (!registered) {
        g_text = d2d_text_format(kFontDip, DWRITE_TEXT_ALIGNMENT_LEADING, true);
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kClassName;
        if (!RegisterClassExW(&wc)) return -1;
        registered = true;
    }

    // Size: the widest item, measured with DirectWrite.
    float width = kMinWidth;
    for (const std::wstring& s : items) {
        IDWriteTextLayout* layout = nullptr;
        if (SUCCEEDED(dwrite_factory()->CreateTextLayout(s.c_str(), (UINT32)s.size(), g_text, 2000, kItemH, &layout))) {
            DWRITE_TEXT_METRICS tm;
            layout->GetMetrics(&tm);
            width = std::max(width, tm.widthIncludingTrailingWhitespace + 2 * kTextPadX);
            layout->Release();
        }
    }
    const UINT dpi = GetDpiForWindow(owner);
    int w = MulDiv((int)width, dpi, 96), h = MulDiv((int)(items.size() * kItemH + 2 * kPad), dpi, 96);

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
    if (!hwnd) return -1;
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
            const int n = (int)menu.items.size();
            switch (msg.wParam) {
            case VK_ESCAPE: case VK_MENU: finish(&menu, -1); break;
            case VK_UP:     menu.hover = menu.hover <= 0 ? n - 1 : menu.hover - 1; InvalidateRect(hwnd, nullptr, FALSE); break;
            case VK_DOWN:   menu.hover = (menu.hover + 1) % n; InvalidateRect(hwnd, nullptr, FALSE); break;
            case VK_RETURN: case VK_SPACE: if (menu.hover >= 0) finish(&menu, menu.hover); break;
            }
            continue;   // menu keys never reach the window underneath
        }
        if (msg.message == WM_CHAR || msg.message == WM_SYSCHAR) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        if (msg.message == WM_ACTIVATEAPP && !msg.wParam) finish(&menu, -1);
    }
    menu.done = true;   // so WM_CAPTURECHANGED below doesn't overwrite the result
    if (GetCapture() == hwnd) ReleaseCapture();
    DestroyWindow(hwnd);
    return menu.result;
}
