#include "ui/sidebar.h"

#include <windowsx.h>

#include <algorithm>

#include "ui/control.h"
#include "ui/d2d.h"
#include "ui/scroll_view.h"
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
    ScrollView scroll;
    const SidebarModel* model = nullptr;
    HoverItem hover;           // item under the mouse (never a heading)
};

Sidebar* from_hwnd(HWND hwnd) { return control_state<Sidebar>(hwnd); }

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

// Item at a client point (pixels), or -1. Headings aren't hit.
int hit_test(const Sidebar* sb, int y_px) {
    float y = surface_dip(sb->surface, y_px) + sb->scroll.pos - kTopPad;
    for (size_t i = 0; i < item_count(sb); i++) {
        const SidebarItem& it = sb->model->items[i];
        float h = item_height(it);
        if (y >= 0 && y < h) return it.kind == SidebarItemKind::Heading ? -1 : (int)i;
        y -= h;
    }
    return -1;
}

// The items or the window size changed: re-measure and keep the scrollbar in step.
void layout(Sidebar* sb) {
    scroll_view_layout(sb->scroll, sb->surface, content_height(sb), view_height(sb), 0);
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
    const float right = size.width - (scroll_view_needed(sb->scroll) ? kScrollbarWidthDip : 0.0f);
    float y = kTopPad - (float)sb->scroll.pos;
    for (size_t i = 0; i < item_count(sb) && y < size.height; i++) {
        const SidebarItem& it = sb->model->items[i];
        const float h = item_height(it);
        if (y + h > 0) {
            if (it.kind == SidebarItemKind::Heading) {
                surface_text(s, it.label, g.heading, D2D1::RectF(kPadX + 6, y, right - kPadX, y + h - 4), t.text_dim);
            } else {
                const bool current = sb->model->current == (int)i;
                const bool hovered = sb->hover.index == (int)i;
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
        control_create_state<Sidebar>(hwnd);
        break;
    case WM_CREATE:
        return scroll_view_init(sb->scroll, hwnd, ((CREATESTRUCTW*)lp)->hInstance) ? 0 : -1;
    case WM_NCDESTROY:
        control_destroy_state(hwnd, sb);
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
    case WM_DPICHANGED_AFTERPARENT:
        control_surface_changed(sb->surface, msg);
        layout(sb);
        return 0;

    case WM_SCROLLBAR_SCROLL:
        if (scroll_view_scroll_to(sb->scroll, (int)wp)) InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL:
        if (scroll_view_wheel(sb->scroll, wp, (int)kItemH)) InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_MOUSEMOVE:
        if (hover_item_move(sb->hover, hwnd, hit_test(sb, GET_Y_LPARAM(lp)))) InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_MOUSELEAVE:
        if (hover_item_leave(sb->hover)) InvalidateRect(hwnd, nullptr, FALSE);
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
    if (!init_shared() || !control_register_class(inst, kClassName, wnd_proc)) return nullptr;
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
    hover_item_reset(sb->hover);
    layout(sb);
    InvalidateRect(hwnd, nullptr, FALSE);
}
