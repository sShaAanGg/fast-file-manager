#pragma once
// Sidebar: a custom Direct2D child window (decisions 0005, 0006) showing a SidebarModel as a
// flat list with section headings. It only *reads* the model; the owner changes it and calls
// sidebar_model_changed().
//
// Keyboard (when it has the focus, reached with Tab): Up/Down/Home/End move a cursor over the
// items, drawn as a focus ring; Enter opens the item; the context-menu key or Shift+F10 opens
// its menu. The cursor starts on the current folder's item.
//
// Notifications sent to the parent window:
//   WM_SIDEBAR_ACTIVATE   wParam = item index; lParam = 1 from the keyboard, 0 from a click
//   WM_SIDEBAR_CONTEXT    wParam = item index, lParam = screen point (MAKELPARAM)
//                         (item right-clicked, or the menu key pressed)

#include <windows.h>

#include "model/sidebar.h"

constexpr UINT WM_SIDEBAR_ACTIVATE = WM_USER + 120;
constexpr UINT WM_SIDEBAR_CONTEXT  = WM_USER + 121;

// Width the owner should give the sidebar, in DIPs.
constexpr float kSidebarWidthDip = 200.0f;

HWND sidebar_create(HWND parent, HINSTANCE inst, int control_id);
void sidebar_set_model(HWND sidebar, const SidebarModel* model);
void sidebar_model_changed(HWND sidebar);
