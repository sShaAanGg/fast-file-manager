#include "ui/scrollbar.h"

#include <windowsx.h>

#include <algorithm>

#include "ui/d2d.h"
#include "ui/theme.h"

namespace {

const wchar_t kClassName[] = L"FfmScrollbar";

constexpr float kPadY        = 2.0f;    // DIPs of track inset at each end
constexpr float kThinW       = 4.0f;    // thumb width at rest
constexpr float kWideW       = 8.0f;    // thumb width while hovered/dragged
constexpr float kMinThumb    = 24.0f;   // shortest thumb, so it stays grabbable
constexpr UINT_PTR kRepeatTimer = 1;
constexpr UINT kRepeatDelayMs = 300, kRepeatRateMs = 50;

struct Scrollbar {
    D2DSurface surface;
    int content = 0, page = 0, pos = 0;
    bool hover = false;
    bool tracking_leave = false;
    bool dragging = false;
    float drag_offset = 0;     // DIPs between the grab point and the thumb top
    int page_dir = 0;          // -1 / +1 while holding the mouse on the track
    float page_target = 0;     // DIPs: where the track was pressed
};

Scrollbar* from_hwnd(HWND hwnd) { return (Scrollbar*)GetWindowLongPtrW(hwnd, GWLP_USERDATA); }

struct Geometry {
    float track_top, track_len, thumb_top, thumb_len;
};

Geometry geometry(const Scrollbar* sb) {
    D2D1_SIZE_F size = surface_size_dip(sb->surface);
    Geometry g;
    g.track_top = kPadY;
    g.track_len = std::max(0.0f, size.height - 2 * kPadY);
    const int range = std::max(1, sb->content - sb->page);
    g.thumb_len = std::clamp(g.track_len * sb->page / (float)std::max(1, sb->content), kMinThumb, g.track_len);
    g.thumb_top = g.track_top + (g.track_len - g.thumb_len) * std::clamp(sb->pos / (float)range, 0.0f, 1.0f);
    return g;
}

// Thumb top (DIPs) -> scroll position.
int position_for_thumb_top(const Scrollbar* sb, const Geometry& g, float thumb_top) {
    const float movable = g.track_len - g.thumb_len;
    if (movable <= 0) return 0;
    const float fraction = std::clamp((thumb_top - g.track_top) / movable, 0.0f, 1.0f);
    return (int)(fraction * (sb->content - sb->page) + 0.5f);
}

void request(HWND hwnd, int pos) {
    SendMessageW(GetParent(hwnd), WM_SCROLLBAR_SCROLL, (WPARAM)std::max(0, pos), 0);
}

// One page step toward page_target; stops once the thumb covers the target.
void page_step(HWND hwnd, Scrollbar* sb) {
    Geometry g = geometry(sb);
    if (sb->page_dir < 0 && sb->page_target >= g.thumb_top) return;
    if (sb->page_dir > 0 && sb->page_target <= g.thumb_top + g.thumb_len) return;
    request(hwnd, sb->pos + sb->page_dir * sb->page);
}

void paint(Scrollbar* sb) {
    D2DSurface& s = sb->surface;
    if (!surface_begin(s)) return;
    const Palette& t = theme();
    D2D1_SIZE_F size = surface_size_dip(s);
    const bool wide = sb->hover || sb->dragging;

    s.rt->Clear(d2d_color(wide ? t.scroll_track : t.window_bg));
    Geometry g = geometry(sb);
    const float w = wide ? kWideW : kThinW;
    const float x = (size.width - w) / 2;
    surface_fill_rounded(s, D2D1::RectF(x, g.thumb_top, x + w, g.thumb_top + g.thumb_len), w / 2,
                         wide ? t.scroll_thumb_hover : t.scroll_thumb);
    surface_end(s);
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Scrollbar* sb = from_hwnd(hwnd);
    switch (msg) {
    case WM_NCCREATE:
        sb = new Scrollbar();
        surface_init(sb->surface, hwnd);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)sb);
        break;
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
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_DPICHANGED_AFTERPARENT:
        surface_dpi_changed(sb->surface);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_MOUSEMOVE: {
        if (!sb->tracking_leave) {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
            sb->tracking_leave = TrackMouseEvent(&tme);
        }
        if (!sb->hover) {
            sb->hover = true;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        if (sb->dragging) {
            float y = surface_dip(sb->surface, GET_Y_LPARAM(lp));
            request(hwnd, position_for_thumb_top(sb, geometry(sb), y - sb->drag_offset));
        } else if (sb->page_dir) {
            sb->page_target = surface_dip(sb->surface, GET_Y_LPARAM(lp));
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        sb->tracking_leave = false;
        sb->hover = false;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
        SetCapture(hwnd);
        float y = surface_dip(sb->surface, GET_Y_LPARAM(lp));
        Geometry g = geometry(sb);
        if (y >= g.thumb_top && y <= g.thumb_top + g.thumb_len) {   // grab the thumb
            sb->dragging = true;
            sb->drag_offset = y - g.thumb_top;
        } else {                                                    // page toward the click, repeating
            sb->page_dir = y < g.thumb_top ? -1 : 1;
            sb->page_target = y;
            page_step(hwnd, sb);
            SetTimer(hwnd, kRepeatTimer, kRepeatDelayMs, nullptr);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_TIMER:
        if (wp == kRepeatTimer && sb->page_dir) {
            SetTimer(hwnd, kRepeatTimer, kRepeatRateMs, nullptr);
            page_step(hwnd, sb);
        }
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd) ReleaseCapture();
        [[fallthrough]];
    case WM_CAPTURECHANGED:   // also when another window takes the mouse mid-drag
        sb->dragging = false;
        sb->page_dir = 0;
        KillTimer(hwnd, kRepeatTimer);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

HWND scrollbar_create(HWND parent, HINSTANCE inst, int control_id) {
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
    return CreateWindowExW(0, kClassName, L"", WS_CHILD, 0, 0, 0, 0, parent,
                           (HMENU)(INT_PTR)control_id, inst, nullptr);
}

void scrollbar_set(HWND hwnd, int content, int page, int pos) {
    Scrollbar* sb = from_hwnd(hwnd);
    if (!sb) return;
    const bool changed = sb->content != content || sb->page != page || sb->pos != pos;
    sb->content = content;
    sb->page = page;
    sb->pos = pos;
    const bool needed = content > page && page > 0;
    // Our own WS_VISIBLE flag (IsWindowVisible would also be false while a parent is hidden).
    const bool shown = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_VISIBLE) != 0;
    if (needed != shown) ShowWindow(hwnd, needed ? SW_SHOWNA : SW_HIDE);
    if (changed && needed) InvalidateRect(hwnd, nullptr, FALSE);
}
