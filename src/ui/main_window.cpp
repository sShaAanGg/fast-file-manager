#include "ui/main_window.h"

#include <windowsx.h>

#include <algorithm>

#include "ui/button.h"
#include "ui/d2d.h"
#include "ui/file_list.h"
#include "ui/popup_menu.h"
#include "ui/sidebar.h"
#include "ui/theme.h"

namespace {

const wchar_t kClassName[] = L"FfmMainWindow";

enum ControlId { kIdBack = 101, kIdForward, kIdUp, kIdAddress, kIdList, kIdStatus, kIdPin, kIdSidebar };

struct MainWindow {
    HWND hwnd = nullptr;
    HWND back = nullptr, forward = nullptr, up = nullptr, pin = nullptr;
    HWND address = nullptr, list = nullptr, status = nullptr, sidebar = nullptr;
    MainWindowListener* listener = nullptr;
    const FolderModel* model = nullptr;
    const SidebarModel* sidebar_model = nullptr;
    RECT divider = {};             // 1-pixel line between the sidebar and the list
    HFONT font = nullptr;
    int font_height = 16;          // pixels, for sizing the toolbar row
    UINT dpi = 96;
    std::wstring current_address;  // what Esc restores in the address bar

    // Theme brushes for the GDI-painted parts (background, address box, status line).
    HBRUSH bg_brush = nullptr;
    HBRUSH edit_brush = nullptr;
    // The address box is a border-less native EDIT; we draw its frame ourselves (decision 0004).
    RECT address_frame = {};
    bool address_focused = false;
};

MainWindow* from_hwnd(HWND hwnd) { return hwnd ? (MainWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA) : nullptr; }

int scale(const MainWindow* mw, int dip) { return MulDiv(dip, (int)mw->dpi, 96); }

// The system UI font (Segoe UI 9 pt) at this window's DPI, applied to the remaining native
// controls (address box, status line).
void update_font(MainWindow* mw) {
    NONCLIENTMETRICSW ncm = {};
    ncm.cbSize = sizeof(ncm);
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, mw->dpi);
    HFONT font = CreateFontIndirectW(&ncm.lfMessageFont);
    for (HWND c : { mw->address, mw->status })
        SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    if (mw->font) DeleteObject(mw->font);
    mw->font = font;

    HDC dc = GetDC(mw->hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, old);
    ReleaseDC(mw->hwnd, dc);
    mw->font_height = tm.tmHeight;
}

void layout(MainWindow* mw) {
    RECT rc;
    GetClientRect(mw->hwnd, &rc);
    const int pad = scale(mw, 6);
    const int bar_h = std::max(scale(mw, 28), mw->font_height + scale(mw, 10));
    const int btn_w = scale(mw, 32);
    const int gap = scale(mw, 2);
    const int status_h = mw->font_height + scale(mw, 8);

    int x = pad;
    HDWP dwp = BeginDeferWindowPos(8);
    for (HWND b : { mw->back, mw->forward, mw->up }) {
        dwp = DeferWindowPos(dwp, b, nullptr, x, pad, btn_w, bar_h, SWP_NOZORDER);
        x += btn_w + gap;
    }
    x += pad - gap;
    // Pin toggle at the right end of the row.
    const int pin_x = std::max(x, (int)rc.right - pad - btn_w);
    dwp = DeferWindowPos(dwp, mw->pin, nullptr, pin_x, pad, btn_w, bar_h, SWP_NOZORDER);
    // Address box: we paint a frame (address_frame) and place the border-less EDIT inside it.
    // A single-line EDIT draws its text at the top, so it is exactly one line tall and centered.
    const int frame_h = std::min(bar_h, mw->font_height + scale(mw, 12));
    const int frame_w = std::max(0, pin_x - gap - x);
    mw->address_frame = { x, pad + (bar_h - frame_h) / 2, x + frame_w, pad + (bar_h - frame_h) / 2 + frame_h };
    const int inset_x = scale(mw, 8);
    dwp = DeferWindowPos(dwp, mw->address, nullptr, x + inset_x, mw->address_frame.top + (frame_h - mw->font_height) / 2,
                         std::max(0, frame_w - 2 * inset_x), mw->font_height, SWP_NOZORDER);

    const int list_y = pad + bar_h + pad;
    const int status_y = std::max(list_y, (int)rc.bottom - status_h);
    // Sidebar on the left, a 1 px divider, then the file list.
    const int side_w = std::min(scale(mw, (int)kSidebarWidthDip), std::max(0, (int)rc.right / 2));
    dwp = DeferWindowPos(dwp, mw->sidebar, nullptr, 0, list_y, side_w, status_y - list_y, SWP_NOZORDER);
    mw->divider = { side_w, list_y, side_w + 1, status_y };
    dwp = DeferWindowPos(dwp, mw->list, nullptr, side_w + 1, list_y, std::max(0, (int)rc.right - side_w - 1),
                         status_y - list_y, SWP_NOZORDER);
    dwp = DeferWindowPos(dwp, mw->status, nullptr, pad, status_y, std::max(0, (int)rc.right - 2 * pad), status_h, SWP_NOZORDER);
    EndDeferWindowPos(dwp);
    InvalidateRect(mw->hwnd, nullptr, FALSE);   // repaint the address frame and background
}

void update_brushes(MainWindow* mw) {
    const Palette& t = theme();
    if (mw->bg_brush) DeleteObject(mw->bg_brush);
    if (mw->edit_brush) DeleteObject(mw->edit_brush);
    mw->bg_brush = CreateSolidBrush(theme_colorref(t.window_bg));
    mw->edit_brush = CreateSolidBrush(theme_colorref(t.edit_bg));
}

// Called when Windows reports a settings change that may switch light/dark/high contrast.
void apply_theme(MainWindow* mw) {
    if (!theme_reload()) return;
    update_brushes(mw);
    theme_apply_title_bar(mw->hwnd);
    RedrawWindow(mw->hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

// Background plus the address box frame (everything not covered by a child window).
void paint_chrome(MainWindow* mw, HDC dc) {
    RECT rc;
    GetClientRect(mw->hwnd, &rc);
    FillRect(dc, &rc, mw->bg_brush);

    const Palette& t = theme();
    HBRUSH divider = CreateSolidBrush(theme_colorref(t.separator));
    FillRect(dc, &mw->divider, divider);
    DeleteObject(divider);

    const RECT& f = mw->address_frame;
    if (f.right <= f.left) return;
    HPEN pen = CreatePen(PS_SOLID, mw->address_focused ? scale(mw, 2) : 1,
                         theme_colorref(mw->address_focused ? t.accent : t.edit_border));
    HGDIOBJ old_pen = SelectObject(dc, pen);
    HGDIOBJ old_brush = SelectObject(dc, mw->edit_brush);
    const int r = scale(mw, 8);
    RoundRect(dc, f.left, f.top, f.right, f.bottom, r, r);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

void focus_address(MainWindow* mw) {
    SetFocus(mw->address);
    SendMessageW(mw->address, EM_SETSEL, 0, -1);
}

// Tab / Shift+Tab: address bar -> sidebar -> list -> address bar. (The toolbar buttons have
// keyboard shortcuts instead: Alt+arrows; Explorer skips them too.)
void cycle_focus(MainWindow* mw, HWND from, bool backward) {
    const HWND stops[] = { mw->address, mw->sidebar, mw->list };
    int at = 2;   // from anywhere else (a button), Tab goes to the address bar
    for (int i = 0; i < 3; i++) if (stops[i] == from) at = i;
    const HWND to = stops[(at + (backward ? 2 : 1)) % 3];
    if (to == mw->address) focus_address(mw);
    else SetFocus(to);
    if (to == mw->list) file_list_show_focus(mw->list);
}

std::wstring window_text(HWND hwnd) {
    int n = GetWindowTextLengthW(hwnd);
    std::wstring s(n + 1, L'\0');
    GetWindowTextW(hwnd, &s[0], n + 1);
    s.resize(n);
    return s;
}

bool create_children(MainWindow* mw, HINSTANCE inst) {
    mw->back    = button_create(mw->hwnd, inst, kIdBack, icon::kBack);
    mw->forward = button_create(mw->hwnd, inst, kIdForward, icon::kForward);
    mw->up      = button_create(mw->hwnd, inst, kIdUp, icon::kUp);
    mw->pin     = button_create(mw->hwnd, inst, kIdPin, icon::kStar, icon::kStarFill);
    mw->address = CreateWindowExW(0, L"EDIT", L"",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                  0, 0, 0, 0, mw->hwnd, (HMENU)(INT_PTR)kIdAddress, inst, nullptr);
    mw->sidebar = sidebar_create(mw->hwnd, inst, kIdSidebar);
    mw->list    = file_list_create(mw->hwnd, inst, kIdList);
    mw->status  = CreateWindowExW(0, L"STATIC", L"",
                                  WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS | SS_NOPREFIX,
                                  0, 0, 0, 0, mw->hwnd, (HMENU)(INT_PTR)kIdStatus, inst, nullptr);
    if (!mw->back || !mw->forward || !mw->up || !mw->pin || !mw->address || !mw->sidebar || !mw->list || !mw->status)
        return false;

    sidebar_set_model(mw->sidebar, mw->sidebar_model);
    file_list_set_model(mw->list, mw->model);
    update_brushes(mw);
    update_font(mw);
    layout(mw);
    return true;
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* mw = from_hwnd(hwnd);

    if (msg >= WM_APP && msg <= 0xBFFF) {   // app-defined messages, e.g. loader results
        if (mw) mw->listener->on_app_message(msg, wp, lp);
        return 0;
    }

    switch (msg) {
    case WM_NCCREATE: {
        mw = (MainWindow*)((CREATESTRUCTW*)lp)->lpCreateParams;
        mw->hwnd = hwnd;
        mw->dpi = GetDpiForWindow(hwnd);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)mw);
        break;
    }
    case WM_CREATE:
        return create_children(mw, ((CREATESTRUCTW*)lp)->hInstance) ? 0 : -1;
    case WM_SIZE:
        layout(mw);
        return 0;
    case WM_DPICHANGED: {
        mw->dpi = HIWORD(wp);
        update_font(mw);
        const RECT* r = (const RECT*)lp;   // Windows suggests a new size for the new DPI
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        layout(mw);
        return 0;
    }
    case WM_SETFOCUS:
        SetFocus(mw->list);
        return 0;

    // --- Theme ---
    case WM_ERASEBKGND:
        return 1;          // WM_PAINT draws everything (WS_CLIPCHILDREN keeps it off the children)
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        paint_chrome(mw, dc);   // cheap: one fill and one rounded rectangle
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT:     // address box
        SetBkColor((HDC)wp, theme_colorref(theme().edit_bg));
        SetTextColor((HDC)wp, theme_colorref(theme().edit_text));
        return (LRESULT)mw->edit_brush;
    case WM_CTLCOLORSTATIC:   // status line
        SetBkColor((HDC)wp, theme_colorref(theme().window_bg));
        SetTextColor((HDC)wp, theme_colorref(theme().text_dim));
        return (LRESULT)mw->bg_brush;
    case WM_SETTINGCHANGE:
        if (theme_is_change_message(wp, lp)) apply_theme(mw);
        break;
    case WM_SYSCOLORCHANGE:
    case WM_THEMECHANGED:
        apply_theme(mw);
        break;

    case WM_COMMAND:
        if (LOWORD(wp) == kIdAddress && (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS)) {
            mw->address_focused = HIWORD(wp) == EN_SETFOCUS;   // frame shows an accent border while focused
            RECT f = mw->address_frame;
            InflateRect(&f, scale(mw, 2), scale(mw, 2));
            InvalidateRect(hwnd, &f, FALSE);
            return 0;
        }
        switch (LOWORD(wp)) {
        case kIdBack:    mw->listener->on_back(); SetFocus(mw->list); return 0;
        case kIdForward: mw->listener->on_forward(); SetFocus(mw->list); return 0;
        case kIdUp:      mw->listener->on_up(); SetFocus(mw->list); return 0;
        case kIdPin:     mw->listener->on_toggle_pin(); return 0;
        }
        break;
    case WM_SIDEBAR_ACTIVATE:
        mw->listener->on_sidebar_activate((size_t)wp);
        if (!lp) SetFocus(mw->list);   // a click moves on to the list; the keyboard stays, as in Explorer
        return 0;
    case WM_SIDEBAR_CONTEXT:
        mw->listener->on_sidebar_context((size_t)wp, POINT{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
        return 0;
    case WM_FILELIST_CONTEXT:
        mw->listener->on_list_context((int)(INT_PTR)wp, POINT{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
        return 0;
    case WM_FILELIST_ACTIVATE:
        mw->listener->on_activate_row((size_t)wp);
        return 0;
    case WM_FILELIST_CLICK:
        mw->listener->on_list_click((int)(INT_PTR)wp, (lp & MK_CONTROL) != 0, (lp & MK_SHIFT) != 0);
        return 0;
    case WM_FILELIST_SELECT_ALL:
        mw->listener->on_select_all();
        return 0;
    case WM_FILELIST_MOVE:
        mw->listener->on_list_move((size_t)wp, (lp & MK_CONTROL) != 0, (lp & MK_SHIFT) != 0);
        return 0;
    case WM_FILELIST_SPACE:
        mw->listener->on_list_space(wp != 0);
        return 0;
    case WM_FILELIST_TYPE:
        mw->listener->on_list_type((wchar_t)wp, (uint32_t)lp);
        return 0;
    case WM_APPCOMMAND:   // mouse side buttons and keyboard browser keys
        switch (GET_APPCOMMAND_LPARAM(lp)) {
        case APPCOMMAND_BROWSER_BACKWARD: mw->listener->on_back(); return TRUE;
        case APPCOMMAND_BROWSER_FORWARD:  mw->listener->on_forward(); return TRUE;
        case APPCOMMAND_BROWSER_REFRESH:  mw->listener->on_refresh(); return TRUE;
        }
        break;
    case WM_TIMER:
        mw->listener->on_timer(wp);
        return 0;

    case WM_DESTROY:
        mw->listener->on_closing();
        PostQuitMessage(0);
        return 0;
    case WM_NCDESTROY:
        if (mw) {
            if (mw->font) DeleteObject(mw->font);
            if (mw->bg_brush) DeleteObject(mw->bg_brush);
            if (mw->edit_brush) DeleteObject(mw->edit_brush);
            delete mw;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

HWND main_window_create(HINSTANCE inst, MainWindowListener* listener, const FolderModel* model,
                        const SidebarModel* sidebar, int show) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;   // painted from the theme (WM_ERASEBKGND)
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc)) return nullptr;

    MainWindow* mw = new MainWindow();
    mw->listener = listener;
    mw->model = model;
    mw->sidebar_model = sidebar;

    const UINT dpi = GetDpiForSystem();
    HWND hwnd = CreateWindowExW(0, kClassName, L"ffm", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(1100, dpi, 96), MulDiv(700, dpi, 96),
                                nullptr, nullptr, inst, mw);
    if (!hwnd) return nullptr;   // WM_NCDESTROY already freed `mw` if creation got that far
    theme_apply_title_bar(hwnd);  // before showing, so a dark title bar never flashes light
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    return hwnd;
}

bool main_window_pretranslate(HWND main, MSG* msg) {
    MainWindow* mw = from_hwnd(main);
    if (!mw || (msg->hwnd != main && !IsChild(main, msg->hwnd))) return false;
    const bool in_address = msg->hwnd == mw->address;
    const bool ctrl = GetKeyState(VK_CONTROL) < 0;

    if (msg->message == WM_KEYDOWN) {
        switch (msg->wParam) {
        case VK_RETURN:
            if (in_address) {
                SetFocus(mw->list);
                mw->listener->on_navigate_typed(window_text(mw->address));
                return true;
            }
            break;
        case VK_ESCAPE:
            if (in_address) {
                SetWindowTextW(mw->address, mw->current_address.c_str());
                SetFocus(mw->list);
                return true;
            }
            break;
        case VK_BACK:
            if (!in_address) { mw->listener->on_back(); return true; }
            break;
        case VK_F5:
            mw->listener->on_refresh();
            return true;
        case VK_TAB:
            if (!ctrl) {
                cycle_focus(mw, msg->hwnd, GetKeyState(VK_SHIFT) < 0);
                return true;
            }
            break;
        case VK_F4:
            focus_address(mw);
            return true;
        case 'L':
            if (ctrl) { focus_address(mw); return true; }
            break;
        }
    } else if (msg->message == WM_SYSKEYDOWN) {   // Alt + key
        switch (msg->wParam) {
        case VK_LEFT:  mw->listener->on_back(); return true;
        case VK_RIGHT: mw->listener->on_forward(); return true;
        case VK_UP:    mw->listener->on_up(); return true;
        case 'D':      focus_address(mw); return true;
        }
    }
    return false;
}

void main_window_sidebar_changed(HWND main) {
    if (MainWindow* mw = from_hwnd(main)) sidebar_model_changed(mw->sidebar);
}

int main_window_show_menu(HWND main, POINT screen, const std::vector<MenuCommand>& commands) {
    return popup_menu_show(main, screen, commands);
}

bool main_window_confirm(HWND main, const std::wstring& question) {
    return MessageBoxW(main, question.c_str(), L"ffm", MB_OKCANCEL | MB_ICONQUESTION) == IDOK;
}

void main_window_selection_changed(HWND main, bool reveal_focus) {
    if (MainWindow* mw = from_hwnd(main)) file_list_selection_changed(mw->list, reveal_focus);
}

void main_window_model_changed(HWND main, bool new_folder) {
    if (MainWindow* mw = from_hwnd(main)) file_list_model_changed(mw->list, new_folder);
}

void main_window_set_address(HWND main, const std::wstring& path) {
    if (MainWindow* mw = from_hwnd(main)) {
        mw->current_address = path;
        SetWindowTextW(mw->address, path.c_str());
    }
}

void main_window_set_pin_state(HWND main, bool enabled, bool pinned) {
    if (MainWindow* mw = from_hwnd(main)) {
        EnableWindow(mw->pin, enabled);
        button_set_checked(mw->pin, pinned);
    }
}

void main_window_set_nav_state(HWND main, bool can_back, bool can_forward, bool can_up) {
    if (MainWindow* mw = from_hwnd(main)) {
        EnableWindow(mw->back, can_back);
        EnableWindow(mw->forward, can_forward);
        EnableWindow(mw->up, can_up);
    }
}

void main_window_set_status(HWND main, const std::wstring& text) {
    if (MainWindow* mw = from_hwnd(main)) SetWindowTextW(mw->status, text.c_str());
}

void main_window_set_title(HWND main, const std::wstring& folder_name) {
    std::wstring title = folder_name.empty() ? L"ffm" : folder_name + L" - ffm";
    SetWindowTextW(main, title.c_str());
}
