#pragma once
// The file list: a custom child window drawn with Direct2D + DirectWrite (decision 0001).
//
// It only *reads* the FolderModel it is given; the owner changes the model and then
// calls file_list_model_changed(). All calls must be made on the UI thread.
//
// Notifications sent to the parent window:
//   WM_FILELIST_ACTIVATE   wParam = row index   (row double-clicked)

#include <windows.h>

#include "model/folder_model.h"

constexpr UINT WM_FILELIST_ACTIVATE = WM_USER + 100;

HWND file_list_create(HWND parent, HINSTANCE inst, int control_id);

void file_list_set_model(HWND list, const FolderModel* model);

// Call after changing the model. `reset_scroll` = a different folder is shown.
void file_list_model_changed(HWND list, bool reset_scroll);
