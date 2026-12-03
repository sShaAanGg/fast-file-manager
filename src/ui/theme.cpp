#include "ui/theme.h"

#include <dwmapi.h>
#include <string.h>
#include <wchar.h>

namespace {

// Windows 11 File Explorer-like colors.
const Palette kLight = {
    .dark = 0, .high_contrast = 0,
    .window_bg = 0xFFFFFF, .text = 0x1A1A1A, .text_dim = 0x6B6B6B, .separator = 0xE5E5E5,
    .hover_bg = 0xE5F3FF, .hover_text = 0x1A1A1A,
    .select_bg = 0xCCE8FF, .select_hover_bg = 0xB8DEFF, .select_text = 0x1A1A1A, .accent = 0x005FB8,
    .edit_bg = 0xFFFFFF, .edit_text = 0x1A1A1A, .edit_border = 0xD1D1D1,
    .button_hover_bg = 0xF0F0F0, .button_pressed_bg = 0xE3E3E3,
    .button_glyph = 0x1A1A1A, .button_glyph_disabled = 0xA8A8A8, .focus_ring = 0x1A1A1A,
    .scroll_track = 0xF3F3F3, .scroll_thumb = 0x8A8A8A, .scroll_thumb_hover = 0x5F5F5F,
    .folder = 0xF4C447, .folder_tab = 0xE0A526, .file_fill = 0xFFFFFF, .file_outline = 0x8A9099,
};

const Palette kDark = {
    .dark = 1, .high_contrast = 0,
    .window_bg = 0x191919, .text = 0xF0F0F0, .text_dim = 0x9E9E9E, .separator = 0x333333,
    .hover_bg = 0x2D2D2D, .hover_text = 0xF0F0F0,
    .select_bg = 0x3D3D3D, .select_hover_bg = 0x474747, .select_text = 0xF0F0F0, .accent = 0x60CDFF,
    .edit_bg = 0x2B2B2B, .edit_text = 0xF0F0F0, .edit_border = 0x3F3F3F,
    .button_hover_bg = 0x2D2D2D, .button_pressed_bg = 0x383838,
    .button_glyph = 0xF0F0F0, .button_glyph_disabled = 0x5C5C5C, .focus_ring = 0xF0F0F0,
    .scroll_track = 0x262626, .scroll_thumb = 0x6E6E6E, .scroll_thumb_hover = 0xA0A0A0,
    .folder = 0xE8BA4A, .folder_tab = 0xC9952B, .file_fill = 0x2B2B2B, .file_outline = 0x8E8E8E,
};

uint32_t sys_rgb(int index) {
    COLORREF c = GetSysColor(index);
    return ((uint32_t)GetRValue(c) << 16) | ((uint32_t)GetGValue(c) << 8) | GetBValue(c);
}

Palette high_contrast_palette() {
    const uint32_t window = sys_rgb(COLOR_WINDOW), text = sys_rgb(COLOR_WINDOWTEXT);
    const uint32_t highlight = sys_rgb(COLOR_HIGHLIGHT), highlight_text = sys_rgb(COLOR_HIGHLIGHTTEXT);
    const uint32_t gray = sys_rgb(COLOR_GRAYTEXT);
    return Palette{
        .dark = 0, .high_contrast = 1,
        .window_bg = window, .text = text, .text_dim = gray, .separator = text,
        .hover_bg = highlight, .hover_text = highlight_text,
        .select_bg = highlight, .select_hover_bg = highlight, .select_text = highlight_text, .accent = highlight,
        .edit_bg = window, .edit_text = text, .edit_border = text,
        .button_hover_bg = highlight, .button_pressed_bg = highlight,
        .button_glyph = text, .button_glyph_disabled = gray, .focus_ring = text,
        .scroll_track = window, .scroll_thumb = text, .scroll_thumb_hover = highlight,
        .folder = text, .folder_tab = text, .file_fill = window, .file_outline = text,   // icons in the text color
    };
}

bool high_contrast_on() {
    HIGHCONTRASTW hc = {};
    hc.cbSize = sizeof(hc);
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
}

bool apps_use_dark_theme() {
    // Developer override for testing both palettes without changing the Windows setting.
    wchar_t forced[16];
    if (GetEnvironmentVariableW(L"FFM_THEME", forced, 16) > 0) return _wcsicmp(forced, L"dark") == 0;

    DWORD light = 1, size = sizeof(light);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size) != ERROR_SUCCESS)
        return false;   // setting missing: default to light
    return light == 0;
}

Palette g_palette;
bool g_loaded = false;

}  // namespace

const Palette& theme() {
    if (!g_loaded) theme_reload();
    return g_palette;
}

bool theme_reload() {
    Palette p = high_contrast_on() ? high_contrast_palette() : (apps_use_dark_theme() ? kDark : kLight);
    bool changed = !g_loaded || memcmp(&p, &g_palette, sizeof(p)) != 0;   // safe: no padding
    g_palette = p;
    g_loaded = true;
    return changed;
}

void theme_apply_title_bar(HWND hwnd) {
    BOOL dark = theme().dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
}

bool theme_is_change_message(WPARAM wp, LPARAM lp) {
    if (wp == SPI_SETHIGHCONTRAST) return true;
    return lp && wcscmp((const wchar_t*)lp, L"ImmersiveColorSet") == 0;
}
