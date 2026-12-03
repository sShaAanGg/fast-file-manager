#pragma once
// The file list: a custom child window drawn with Direct2D + DirectWrite (decision 0001).
//
// It only *reads* the FolderModel it is given; the owner changes the model and then
// calls file_list_model_changed(). All calls must be made on the UI thread.
//
// Notifications sent to the parent window (the list never changes the selection itself):
//   WM_FILELIST_ACTIVATE    wParam = row index   (row double-clicked)
//   WM_FILELIST_CLICK       wParam = row index, or (WPARAM)-1 for empty space;
//                           lParam = MK_CONTROL / MK_SHIFT flags held during the click
//   WM_FILELIST_SELECT_ALL  (Ctrl+A)
//   WM_FILELIST_MOVE        wParam = row the focus moves to (arrows, PgUp/PgDn, Home/End);
//                           lParam = MK_CONTROL / MK_SHIFT flags
//   WM_FILELIST_SPACE       wParam = 1 if Ctrl is held
//   WM_FILELIST_TYPE        wParam = character typed (type-to-find); lParam = message time, ms
//   WM_FILELIST_CONTEXT     wParam = row right-clicked, or (WPARAM)-1 for empty space;
//                           lParam = screen point (MAKELPARAM) for the menu.
//                           The menu key / Shift+F10 sends it for the focused row.
// Enter sends WM_FILELIST_ACTIVATE for the focused row.

#include <windows.h>

#include "model/folder_model.h"

constexpr UINT WM_FILELIST_ACTIVATE   = WM_USER + 100;
constexpr UINT WM_FILELIST_CLICK      = WM_USER + 101;
constexpr UINT WM_FILELIST_SELECT_ALL = WM_USER + 102;
constexpr UINT WM_FILELIST_MOVE       = WM_USER + 103;
constexpr UINT WM_FILELIST_SPACE      = WM_USER + 104;
constexpr UINT WM_FILELIST_TYPE       = WM_USER + 105;
constexpr UINT WM_FILELIST_CONTEXT    = WM_USER + 106;

HWND file_list_create(HWND parent, HINSTANCE inst, int control_id);

void file_list_set_model(HWND list, const FolderModel* model);

// Call after changing the model. `reset_scroll` = a different folder is shown; the list then
// starts at the top, or at the focused row if the model has one (e.g. the folder you came from).
void file_list_model_changed(HWND list, bool reset_scroll);

// Shows the focus rectangle, as after a key press (the focus arrived with Tab).
void file_list_show_focus(HWND list);

// Call after changing only the selection or focus. `reveal_focus`: scroll the focused row into view.
void file_list_selection_changed(HWND list, bool reveal_focus);
