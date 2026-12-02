#include "ui/main_window.h"

#include <algorithm>

#include "ui/file_list.h"

namespace {

const wchar_t kClassName[] = L"FfmMainWindow";

enum ControlId { kIdBack = 101, kIdForward, kIdUp, kIdAddress, kIdList, kIdStatus };

struct MainWindow {
    HWND hwnd = nullptr;
    HWND back = nullptr, forward = nullptr, up = nullptr;
    HWND address = nullptr, list = nullptr, status = nullptr;
    MainWindowListener* listener = nullptr;
    const FolderModel* model = nullptr;
    HFONT font = nullptr;
    int font_height = 16;          // pixels, for sizing the toolbar row
    UINT dpi = 96;
    std::wstring current_address;  // what Esc restores in the address bar
};

MainWindow* from_hwnd(HWND hwnd) { return hwnd ? (MainWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA) : nullptr; }

int scale(const MainWindow* mw, int dip) { return MulDiv(dip, (int)mw->dpi, 96); }

// The system UI font (Segoe UI 9 pt) at this window's DPI, applied to the native controls.
void update_font(MainWindow* mw) {
    NONCLIENTMETRICSW ncm = {};
    ncm.cbSize = sizeof(ncm);
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, mw->dpi);
    HFONT font = CreateFontIndirectW(&ncm.lfMessageFont);
    for (HWND c : { mw->back, mw->forward, mw->up, mw->address, mw->status })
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
    HDWP dwp = BeginDeferWindowPos(6);
    for (HWND b : { mw->back, mw->forward, mw->up }) {
        dwp = DeferWindowPos(dwp, b, nullptr, x, pad, btn_w, bar_h, SWP_NOZORDER);
        x += btn_w + gap;
    }
    x += pad - gap;
    // A single-line EDIT draws its text at the top, so size it to the font and center it in the row.
    const int edit_h = std::min(bar_h, mw->font_height + scale(mw, 8));
    dwp = DeferWindowPos(dwp, mw->address, nullptr, x, pad + (bar_h - edit_h) / 2,
                         std::max(0, (int)rc.right - x - pad), edit_h, SWP_NOZORDER);

    const int list_y = pad + bar_h + pad;
    const int status_y = std::max(list_y, (int)rc.bottom - status_h);
    dwp = DeferWindowPos(dwp, mw->list, nullptr, 0, list_y, rc.right, status_y - list_y, SWP_NOZORDER);
    dwp = DeferWindowPos(dwp, mw->status, nullptr, pad, status_y, std::max(0, (int)rc.right - 2 * pad), status_h, SWP_NOZORDER);
    EndDeferWindowPos(dwp);
}

void focus_address(MainWindow* mw) {
    SetFocus(mw->address);
    SendMessageW(mw->address, EM_SETSEL, 0, -1);
}

std::wstring window_text(HWND hwnd) {
    int n = GetWindowTextLengthW(hwnd);
    std::wstring s(n + 1, L'\0');
    GetWindowTextW(hwnd, &s[0], n + 1);
    s.resize(n);
    return s;
}

HWND make_button(MainWindow* mw, HINSTANCE inst, const wchar_t* text, int id) {
    return CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                           0, 0, 0, 0, mw->hwnd, (HMENU)(INT_PTR)id, inst, nullptr);
}

bool create_children(MainWindow* mw, HINSTANCE inst) {
    mw->back    = make_button(mw, inst, L"←", kIdBack);      // ←
    mw->forward = make_button(mw, inst, L"→", kIdForward);   // →
    mw->up      = make_button(mw, inst, L"↑", kIdUp);        // ↑
    mw->address = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                  0, 0, 0, 0, mw->hwnd, (HMENU)(INT_PTR)kIdAddress, inst, nullptr);
    mw->list    = file_list_create(mw->hwnd, inst, kIdList);
    mw->status  = CreateWindowExW(0, L"STATIC", L"",
                                  WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS | SS_NOPREFIX,
                                  0, 0, 0, 0, mw->hwnd, (HMENU)(INT_PTR)kIdStatus, inst, nullptr);
    if (!mw->back || !mw->forward || !mw->up || !mw->address || !mw->list || !mw->status) return false;

    file_list_set_model(mw->list, mw->model);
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
    case WM_CTLCOLORSTATIC:   // status line: window background instead of dialog grey
        SetBkColor((HDC)wp, GetSysColor(COLOR_WINDOW));
        SetTextColor((HDC)wp, GetSysColor(COLOR_WINDOWTEXT));
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case kIdBack:    mw->listener->on_back(); SetFocus(mw->list); return 0;
        case kIdForward: mw->listener->on_forward(); SetFocus(mw->list); return 0;
        case kIdUp:      mw->listener->on_up(); SetFocus(mw->list); return 0;
        }
        break;
    case WM_FILELIST_ACTIVATE:
        mw->listener->on_activate_row((size_t)wp);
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
            delete mw;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

HWND main_window_create(HINSTANCE inst, MainWindowListener* listener, const FolderModel* model, int show) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc)) return nullptr;

    MainWindow* mw = new MainWindow();
    mw->listener = listener;
    mw->model = model;

    const UINT dpi = GetDpiForSystem();
    HWND hwnd = CreateWindowExW(0, kClassName, L"ffm", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(1100, dpi, 96), MulDiv(700, dpi, 96),
                                nullptr, nullptr, inst, mw);
    if (!hwnd) return nullptr;   // WM_NCDESTROY already freed `mw` if creation got that far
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

void main_window_model_changed(HWND main, bool new_folder) {
    if (MainWindow* mw = from_hwnd(main)) file_list_model_changed(mw->list, new_folder);
}

void main_window_set_address(HWND main, const std::wstring& path) {
    if (MainWindow* mw = from_hwnd(main)) {
        mw->current_address = path;
        SetWindowTextW(mw->address, path.c_str());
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
