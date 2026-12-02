#include "ui/sidebar.h"

#include <windowsx.h>

#include <algorithm>

#include "ui/d2d.h"
#include "ui/scrollbar.h"
#include "ui/theme.h"

namespace {

const wchar_t kClassName[] = L"FfmSidebar";

constexpr float kTopPad    = 4.0f;
constexpr float kHeadingH  = 30.0f;
constexpr float kItemH     = 28.0f;
constexpr float kPadX      = 8.0f;    // item highlight inset from the edges
constexpr float kIconX     = 18.0f;   // icon center, from the left edge
constexpr float kTextX     = 34.0f;
constexpr float kIndent    = 16.0f;
constexpr float kFontDip   = 12.0f;
constexpr float kIconDip   = 14.0f;

namespace glyph {
constexpr wchar_t kFolder = 0xE8B7;
constexpr wchar_t kHome   = 0xE80F;
constexpr wchar_t kLinux  = 0xE756;   // "CommandPrompt": stands in for a distro
}

struct Shared {
    IDWriteTextFormat* text = nullptr;
    IDWriteTextFormat* heading = nullptr;
    IDWriteTextFormat* icon = nullptr;
} g;

struct Sidebar {
    D2DSurface surface;
    HWND scrollbar = nullptr;
    const SidebarModel* model = nullptr;
    int scroll = 0;            // DIPs
    int hover = -1;
    bool tracking_leave = false;
};

Sidebar* from_hwnd(HWND hwnd) { return (Sidebar*)GetWindowLongPtrW(hwnd, GWLP_USERDATA); }

bool init_shared() {
    if (g.text) return true;
    if (!d2d_init()) return false;
    g.text = d2d_text_format(kFontDip, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    g.heading = d2d_text_format(kFontDip, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    if (g.heading) g.heading->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_FAR);   // sits low, near its items
    g.icon = d2d_icon_format(kIconDip);
    return g.text && g.heading && g.icon;
}

float item_height(const SidebarItem& it) { return it.kind == SidebarItemKind::Heading ? kHeadingH : kItemH; }

size_t item_count(const Sidebar* sb) { return sb->model ? sb->model->items.size() : 0; }

int content_height(const Sidebar* sb) {
    float h = kTopPad;
    for (size_t i = 0; i < item_count(sb); i++) h += item_height(sb->model->items[i]);
    return (int)(h + kTopPad);
}

int view_height(const Sidebar* sb) { return (int)surface_size_dip(sb->surface).height; }
int max_scroll(const Sidebar* sb) { return std::max(0, content_height(sb) - view_height(sb)); }
bool scrollbar_needed(const Sidebar* sb) { return content_height(sb) > view_height(sb); }

// Item at a client point (pixels), or -1. Headings aren't hit.
int hit_test(const Sidebar* sb, int y_px) {
    float y = surface_dip(sb->surface, y_px) + sb->scroll - kTopPad;
    for (size_t i = 0; i < item_count(sb); i++) {
        const SidebarItem& it = sb->model->items[i];
        float h = item_height(it);
        if (y >= 0 && y < h) return it.kind == SidebarItemKind::Heading ? -1 : (int)i;
        y -= h;
    }
    return -1;
}

void update_scrollbar(Sidebar* sb) {
    sb->scroll = std::clamp(sb->scroll, 0, max_scroll(sb));
    RECT rc;
    GetClientRect(sb->surface.hwnd, &rc);
    const int w = surface_px(sb->surface, kScrollbarWidthDip);
    SetWindowPos(sb->scrollbar, nullptr, rc.right - w, 0, w, rc.bottom, SWP_NOZORDER | SWP_NOACTIVATE);
    scrollbar_set(sb->scrollbar, content_height(sb), view_height(sb), sb->scroll);
}

void scroll_to(Sidebar* sb, int y) {
    y = std::clamp(y, 0, max_scroll(sb));
    if (y == sb->scroll) return;
    sb->scroll = y;
    scrollbar_set(sb->scrollbar, content_height(sb), view_height(sb), sb->scroll);
    InvalidateRect(sb->surface.hwnd, nullptr, FALSE);
}

wchar_t icon_for(SidebarItemKind kind) {
    switch (kind) {
    case SidebarItemKind::WslRoot: return glyph::kLinux;
    case SidebarItemKind::WslHome: return glyph::kHome;
    default:                       return glyph::kFolder;
    }
}

void paint(Sidebar* sb) {
    D2DSurface& s = sb->surface;
    if (!surface_begin(s)) return;
    const Palette& t = theme();
    s.rt->Clear(d2d_color(t.window_bg));
    s.rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);   // icons (see ui/button)

    const D2D1_SIZE_F size = surface_size_dip(s);
    const float right = size.width - (scrollbar_needed(sb) ? kScrollbarWidthDip : 0.0f);
    float y = kTopPad - (float)sb->scroll;
    for (size_t i = 0; i < item_count(sb) && y < size.height; i++) {
        const SidebarItem& it = sb->model->items[i];
        const float h = item_height(it);
        if (y + h > 0) {
            if (it.kind == SidebarItemKind::Heading) {
                surface_text(s, it.label, g.heading, D2D1::RectF(kPadX + 6, y, right - kPadX, y + h - 4), t.text_dim);
            } else {
                const bool current = sb->model->current == (int)i;
                const bool hovered = sb->hover == (int)i;
                const float indent = it.indent * kIndent;
                const D2D1_RECT_F row = D2D1::RectF(kPadX, y + 1, right - kPadX, y + h - 1);
                if (current || hovered)
                    surface_fill_rounded(s, row, 4.0f, current ? t.button_pressed_bg : t.button_hover_bg);
                if (current)   // accent bar, like the Windows 11 navigation pane
                    surface_fill_rounded(s, D2D1::RectF(kPadX, y + h / 2 - 8, kPadX + 3, y + h / 2 + 8), 1.5f, t.accent);

                const uint32_t color = (current || hovered) && t.high_contrast ? t.hover_text : t.text;
                surface_text(s, std::wstring(1, icon_for(it.kind)), g.icon,
                             D2D1::RectF(indent + kIconX - 10, y, indent + kIconX + 10, y + h), color);
                surface_text(s, it.label, g.text, D2D1::RectF(indent + kTextX, y, right - kPadX - 4, y + h), color);
            }
        }
        y += h;
    }
    surface_end(s);
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Sidebar* sb = from_hwnd(hwnd);
    switch (msg) {
    case WM_NCCREATE:
        sb = new Sidebar();
        surface_init(sb->surface, hwnd);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)sb);
        break;
    case WM_CREATE:
        sb->scrollbar = scrollbar_create(hwnd, ((CREATESTRUCTW*)lp)->hInstance, 1);
        return sb->scrollbar ? 0 : -1;
    case WM_NCDESTROY:
        if (sb) {
            surface_release(sb->surface);
            delete sb;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        }
        break;

    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        paint(sb);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        surface_resize(sb->surface);
        update_scrollbar(sb);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_DPICHANGED_AFTERPARENT:
        surface_dpi_changed(sb->surface);
        update_scrollbar(sb);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_SCROLLBAR_SCROLL:
        scroll_to(sb, (int)wp);
        return 0;
    case WM_MOUSEWHEEL:
        scroll_to(sb, sb->scroll - GET_WHEEL_DELTA_WPARAM(wp) * (int)(3 * kItemH) / WHEEL_DELTA);
        return 0;

    case WM_MOUSEMOVE: {
        if (!sb->tracking_leave) {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
            sb->tracking_leave = TrackMouseEvent(&tme);
        }
        int item = hit_test(sb, GET_Y_LPARAM(lp));
        if (item != sb->hover) {
            sb->hover = item;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        sb->tracking_leave = false;
        if (sb->hover != -1) {
            sb->hover = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONUP: {   // single click opens, like Explorer's navigation pane
        int item = hit_test(sb, GET_Y_LPARAM(lp));
        if (item >= 0) SendMessageW(GetParent(hwnd), WM_SIDEBAR_ACTIVATE, (WPARAM)item, 0);
        return 0;
    }
    case WM_RBUTTONUP: {
        int item = hit_test(sb, GET_Y_LPARAM(lp));
        if (item >= 0) {
            POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            ClientToScreen(hwnd, &pt);
            SendMessageW(GetParent(hwnd), WM_SIDEBAR_CONTEXT, (WPARAM)item, MAKELPARAM(pt.x, pt.y));
        }
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

HWND sidebar_create(HWND parent, HINSTANCE inst, int control_id) {
    if (!init_shared()) return nullptr;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kClassName;
        if (!RegisterClassExW(&wc)) return nullptr;
        registered = true;
    }
    return CreateWindowExW(0, kClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 0, 0, parent,
                           (HMENU)(INT_PTR)control_id, inst, nullptr);
}

void sidebar_set_model(HWND hwnd, const SidebarModel* model) {
    if (Sidebar* sb = from_hwnd(hwnd)) {
        sb->model = model;
        sidebar_model_changed(hwnd);
    }
}

void sidebar_model_changed(HWND hwnd) {
    Sidebar* sb = from_hwnd(hwnd);
    if (!sb) return;
    sb->hover = -1;
    update_scrollbar(sb);
    InvalidateRect(hwnd, nullptr, FALSE);
}
