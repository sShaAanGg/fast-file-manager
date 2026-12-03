#include "ui/scroll_view.h"

#include <algorithm>

#include "ui/scrollbar.h"

bool scroll_view_init(ScrollView& v, HWND owner, HINSTANCE inst) {
    v.scrollbar = scrollbar_create(owner, inst, 1);
    return v.scrollbar != nullptr;
}

void scroll_view_layout(ScrollView& v, const D2DSurface& s, int content, int page, float top) {
    v.content = std::max(0, content);
    v.page = std::max(0, page);
    v.pos = std::clamp(v.pos, 0, scroll_view_max(v));

    RECT rc;
    GetClientRect(s.hwnd, &rc);
    const int w = surface_px(s, kScrollbarWidthDip);
    const int top_px = surface_px(s, top);
    SetWindowPos(v.scrollbar, nullptr, rc.right - w, top_px, w, std::max(0, (int)rc.bottom - top_px),
                 SWP_NOZORDER | SWP_NOACTIVATE);
    scrollbar_set(v.scrollbar, v.content, v.page, v.pos);
}

bool scroll_view_scroll_to(ScrollView& v, int y) {
    y = std::clamp(y, 0, scroll_view_max(v));
    if (y == v.pos) return false;
    v.pos = y;
    scrollbar_set(v.scrollbar, v.content, v.page, v.pos);
    return true;
}

bool scroll_view_wheel(ScrollView& v, WPARAM wp, int line) {
    UINT lines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
    const int delta = GET_WHEEL_DELTA_WPARAM(wp);   // 120 per notch; less on smooth-scrolling devices
    const int step = (lines == WHEEL_PAGESCROLL) ? v.page : (int)lines * line;
    return scroll_view_scroll_to(v, v.pos - delta * step / WHEEL_DELTA);
}
