#pragma once
// Icon button drawn with Direct2D (decisions 0004, 0005): a glyph from the Windows icon font
// with hover, pressed, disabled, keyboard-focus and (optionally) checked states.
//
// Notifies its parent like a native button: WM_COMMAND with BN_CLICKED and the control id.
// Use EnableWindow() to disable it.

#include <windows.h>

// `glyph` is drawn normally; `checked_glyph` (if not 0) replaces it in the accent color while checked.
HWND button_create(HWND parent, HINSTANCE inst, int control_id, wchar_t glyph, wchar_t checked_glyph = 0);

void button_set_checked(HWND button, bool checked);
