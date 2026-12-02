#pragma once
// Sidebar: a custom Direct2D child window (decisions 0005, 0006) showing a SidebarModel as a
// flat list with section headings. It only *reads* the model; the owner changes it and calls
// sidebar_model_changed().
//
// Notifications sent to the parent window:
//   WM_SIDEBAR_ACTIVATE   wParam = item index                     (item clicked)
//   WM_SIDEBAR_CONTEXT    wParam = item index, lParam = screen point (MAKELPARAM)   (item right-clicked)

#include <windows.h>

#include "model/sidebar.h"

constexpr UINT WM_SIDEBAR_ACTIVATE = WM_USER + 120;
constexpr UINT WM_SIDEBAR_CONTEXT  = WM_USER + 121;

// Width the owner should give the sidebar, in DIPs.
constexpr float kSidebarWidthDip = 200.0f;

HWND sidebar_create(HWND parent, HINSTANCE inst, int control_id);
void sidebar_set_model(HWND sidebar, const SidebarModel* model);
void sidebar_model_changed(HWND sidebar);
