#pragma once
// Plumbing shared by our custom controls (decision 0005: one child window per control).
// Each control keeps its own window procedure; these helpers replace the parts that were
// identical in every one of them. UI thread only.

#include <windows.h>

#include "ui/d2d.h"

// Registers a window class once per process (later calls are no-ops). Arrow cursor, no
// background brush (controls paint every pixel). `style` adds class styles, e.g. CS_DBLCLKS.
bool control_register_class(HINSTANCE inst, const wchar_t* class_name, WNDPROC proc, UINT style = 0);

// --- Per-window state ------------------------------------------------------------------
// A control's state struct (with a `D2DSurface surface` member) lives on the heap and is
// reached through GWLP_USERDATA:
//
//   case WM_NCCREATE:  control_create_state<FileList>(hwnd); break;
//   case WM_NCDESTROY: control_destroy_state(hwnd, fl); break;
//   elsewhere:         FileList* fl = control_state<FileList>(hwnd);

template <class T> T* control_state(HWND hwnd) { return (T*)GetWindowLongPtrW(hwnd, GWLP_USERDATA); }

template <class T> T* control_create_state(HWND hwnd) {
    T* state = new T();
    surface_init(state->surface, hwnd);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)state);
    return state;
}

template <class T> void control_destroy_state(HWND hwnd, T* state) {
    if (!state) return;   // WM_NCCREATE never ran (window creation failed early)
    surface_release(state->surface);
    delete state;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
}

// --- Messages every control handles the same way -----------------------------------------

// For WM_SIZE and WM_DPICHANGED_AFTERPARENT: resizes the render target or adopts the new DPI,
// and schedules a repaint. A control that lays out children (e.g. a scrollbar) does that after.
void control_surface_changed(D2DSurface& s, UINT msg);

// Call on every WM_MOUSEMOVE: asks Windows for a WM_MOUSELEAVE once per hover.
// The control sets `tracking` back to false when WM_MOUSELEAVE arrives.
void control_track_mouse_leave(HWND hwnd, bool& tracking);

// The item under the mouse in a list-like control (file list rows, sidebar items).
struct HoverItem {
    int index = -1;          // -1: none
    bool tracking = false;   // WM_MOUSELEAVE requested
};

// WM_MOUSEMOVE: `index` is the item now under the mouse (or -1). Returns true if it changed,
// i.e. the control should repaint.
bool hover_item_move(HoverItem& h, HWND hwnd, int index);

// WM_MOUSELEAVE. Returns true if an item was hovered (repaint).
bool hover_item_leave(HoverItem& h);

// Forgets the hovered item without repainting (e.g. the items changed underneath it).
// The next WM_MOUSEMOVE finds it again.
inline void hover_item_reset(HoverItem& h) { h.index = -1; }
