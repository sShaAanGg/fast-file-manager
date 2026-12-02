#pragma once
// Vertical scrollbar drawn with Direct2D (decisions 0004, 0005): a slim thumb that widens
// while hovered or dragged, Windows 11 style. No arrow buttons.
//
// The owner keeps the scroll position; the scrollbar only displays it and reports requests:
//   WM_SCROLLBAR_SCROLL   wParam = requested position (the owner clamps it and calls scrollbar_set)
// Mouse-wheel messages over the scrollbar go to the owner (DefWindowProc forwards them).

#include <windows.h>

constexpr UINT WM_SCROLLBAR_SCROLL = WM_USER + 110;

// Width the owner should reserve for the scrollbar, in DIPs.
constexpr float kScrollbarWidthDip = 12.0f;

HWND scrollbar_create(HWND parent, HINSTANCE inst, int control_id);

// content = total height, page = visible height, pos = top of the visible part (any unit,
// e.g. DIPs). Hides the scrollbar when everything fits.
void scrollbar_set(HWND sb, int content, int page, int pos);
