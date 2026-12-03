#include "ui/control.h"

bool control_register_class(HINSTANCE inst, const wchar_t* class_name, WNDPROC proc, UINT style) {
    WNDCLASSEXW existing = {};
    existing.cbSize = sizeof(existing);
    if (GetClassInfoExW(inst, class_name, &existing)) return true;   // already registered
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = style;
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = class_name;
    return RegisterClassExW(&wc) != 0;
}

void control_surface_changed(D2DSurface& s, UINT msg) {
    if (msg == WM_SIZE) surface_resize(s);
    else if (msg == WM_DPICHANGED_AFTERPARENT) surface_dpi_changed(s);
    InvalidateRect(s.hwnd, nullptr, FALSE);
}

void control_track_mouse_leave(HWND hwnd, bool& tracking) {
    if (tracking) return;
    TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
    tracking = TrackMouseEvent(&tme) != FALSE;
}

bool hover_item_move(HoverItem& h, HWND hwnd, int index) {
    control_track_mouse_leave(hwnd, h.tracking);
    if (index == h.index) return false;
    h.index = index;
    return true;
}

bool hover_item_leave(HoverItem& h) {
    h.tracking = false;
    if (h.index == -1) return false;
    h.index = -1;
    return true;
}
