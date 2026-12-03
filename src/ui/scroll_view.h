#pragma once
// Vertical scrolling for a control whose content is taller than its window: the scroll
// position, clamping, wheel steps, and placing our scrollbar (ui/scrollbar) along its right
// edge. Used by the file list and the sidebar. All sizes are in DIPs.
//
//   WM_CREATE              scroll_view_init(v, hwnd, inst)
//   content or size change scroll_view_layout(v, surface, content_height, view_height, top)
//   WM_SCROLLBAR_SCROLL    if (scroll_view_scroll_to(v, (int)wp)) repaint
//   WM_MOUSEWHEEL          if (scroll_view_wheel(v, wp, row_height)) repaint
//   drawing                offset the content by -v.pos

#include <windows.h>

#include "ui/d2d.h"

struct ScrollView {
    HWND scrollbar = nullptr;   // our scrollbar control, a child of the scrolled window
    int pos = 0;                // how far the content is scrolled
    int content = 0;            // content height
    int page = 0;               // visible height
};

// Creates the scrollbar child. The owner needs WS_CLIPCHILDREN so its drawing doesn't cover it.
bool scroll_view_init(ScrollView& v, HWND owner, HINSTANCE inst);

inline int scroll_view_max(const ScrollView& v) { return v.content > v.page ? v.content - v.page : 0; }

// True while the content doesn't fit, i.e. the scrollbar is shown and its strip
// (kScrollbarWidthDip) is taken from the content's width.
inline bool scroll_view_needed(const ScrollView& v) { return v.content > v.page; }

// Call whenever the content height or the window size changes: records both, clamps the
// position, and places the scrollbar along the right edge from `top` (e.g. below a header)
// to the bottom.
void scroll_view_layout(ScrollView& v, const D2DSurface& s, int content, int page, float top);

// Scrolls to `y` (clamped). Returns true if the position changed: the owner repaints.
bool scroll_view_scroll_to(ScrollView& v, int y);

// WM_MOUSEWHEEL: scrolls by the user's "lines per notch" setting times `line` (or a page,
// if Windows is set to scroll a screen at a time). Returns true if the position changed.
bool scroll_view_wheel(ScrollView& v, WPARAM wp, int line);
