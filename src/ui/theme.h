#pragma once
// Colors for every control (decision 0004). Follows the Windows app theme (light/dark);
// a high-contrast scheme overrides both and uses the system colors.
//
// All colors are 0xRRGGBB. Use d2d_color() for Direct2D, theme_colorref() for GDI.

#include <windows.h>
#include <stdint.h>

struct Palette {
    bool dark;
    bool high_contrast;

    uint32_t window_bg;      // main window, list, sidebar background
    uint32_t text;           // primary text
    uint32_t text_dim;       // secondary text: dates, sizes, headers, hidden items
    uint32_t separator;      // thin lines (under the column header)
    uint32_t hover_bg;       // row under the mouse
    uint32_t hover_text;     // text on hover_bg (differs only in high contrast)

    uint32_t edit_bg;        // address box
    uint32_t edit_text;
    uint32_t edit_border;
    uint32_t edit_border_focus;

    uint32_t folder;         // folder icon body
    uint32_t folder_tab;     // folder icon tab
    uint32_t file_fill;      // file icon page
    uint32_t file_outline;
};

// The current palette. Loads the Windows setting on first use.
const Palette& theme();

// Re-reads the Windows setting (call on WM_SETTINGCHANGE / WM_SYSCOLORCHANGE).
// Returns true if the palette changed.
bool theme_reload();

// 0xRRGGBB -> GDI COLORREF (0x00BBGGRR).
inline COLORREF theme_colorref(uint32_t rgb) {
    return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}

// Makes a top-level window's title bar dark or light to match (documented DWM attribute).
void theme_apply_title_bar(HWND top_level);

// True if a WM_SETTINGCHANGE message (wParam, lParam) may have changed the theme.
bool theme_is_change_message(WPARAM wp, LPARAM lp);
