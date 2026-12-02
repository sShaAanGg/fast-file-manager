#include "ui/theme.h"

#include <dwmapi.h>
#include <wchar.h>

namespace {

// Windows 11 File Explorer-like colors.
const Palette kLight = {
    /*dark*/ false, /*high_contrast*/ false,
    /*window_bg*/ 0xFFFFFF, /*text*/ 0x1A1A1A, /*text_dim*/ 0x6B6B6B, /*separator*/ 0xE5E5E5,
    /*hover_bg*/ 0xE5F3FF, /*hover_text*/ 0x1A1A1A,
    /*edit_bg*/ 0xFFFFFF, /*edit_text*/ 0x1A1A1A, /*edit_border*/ 0xD1D1D1, /*edit_border_focus*/ 0x005FB8,
    /*folder*/ 0xF4C447, /*folder_tab*/ 0xE0A526, /*file_fill*/ 0xFFFFFF, /*file_outline*/ 0x8A9099,
};

const Palette kDark = {
    /*dark*/ true, /*high_contrast*/ false,
    /*window_bg*/ 0x191919, /*text*/ 0xF0F0F0, /*text_dim*/ 0x9E9E9E, /*separator*/ 0x333333,
    /*hover_bg*/ 0x2D2D2D, /*hover_text*/ 0xF0F0F0,
    /*edit_bg*/ 0x2B2B2B, /*edit_text*/ 0xF0F0F0, /*edit_border*/ 0x3F3F3F, /*edit_border_focus*/ 0x60CDFF,
    /*folder*/ 0xE8BA4A, /*folder_tab*/ 0xC9952B, /*file_fill*/ 0x2B2B2B, /*file_outline*/ 0x8E8E8E,
};

uint32_t sys_rgb(int index) {
    COLORREF c = GetSysColor(index);
    return ((uint32_t)GetRValue(c) << 16) | ((uint32_t)GetGValue(c) << 8) | GetBValue(c);
}

Palette high_contrast_palette() {
    Palette p;
    p.dark = false;
    p.high_contrast = true;
    p.window_bg = sys_rgb(COLOR_WINDOW);
    p.text = sys_rgb(COLOR_WINDOWTEXT);
    p.text_dim = sys_rgb(COLOR_GRAYTEXT);
    p.separator = sys_rgb(COLOR_WINDOWTEXT);
    p.hover_bg = sys_rgb(COLOR_HIGHLIGHT);
    p.hover_text = sys_rgb(COLOR_HIGHLIGHTTEXT);
    p.edit_bg = sys_rgb(COLOR_WINDOW);
    p.edit_text = sys_rgb(COLOR_WINDOWTEXT);
    p.edit_border = sys_rgb(COLOR_WINDOWTEXT);
    p.edit_border_focus = sys_rgb(COLOR_HIGHLIGHT);
    p.folder = p.folder_tab = sys_rgb(COLOR_WINDOWTEXT);   // icons in the text color
    p.file_fill = sys_rgb(COLOR_WINDOW);
    p.file_outline = sys_rgb(COLOR_WINDOWTEXT);
    return p;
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

// Field by field (memcmp would also compare the padding after the two bools).
bool same(const Palette& a, const Palette& b) {
    return a.dark == b.dark && a.high_contrast == b.high_contrast &&
           a.window_bg == b.window_bg && a.text == b.text && a.text_dim == b.text_dim &&
           a.separator == b.separator && a.hover_bg == b.hover_bg && a.hover_text == b.hover_text &&
           a.edit_bg == b.edit_bg && a.edit_text == b.edit_text && a.edit_border == b.edit_border &&
           a.edit_border_focus == b.edit_border_focus && a.folder == b.folder &&
           a.folder_tab == b.folder_tab && a.file_fill == b.file_fill && a.file_outline == b.file_outline;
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
    bool changed = !g_loaded || !same(p, g_palette);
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
