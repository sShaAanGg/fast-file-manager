#pragma once
// Main window: Back / Forward / Up buttons, address bar, the file list and a status line.
//
// The window doesn't decide anything itself: it reports user actions to a
// MainWindowListener (implemented by the app layer), and the app tells it what to show.
// This keeps ui/ from depending on app/ (decision 0003, rule 1).

#include <windows.h>

#include <string>
#include <vector>

#include "model/folder_model.h"
#include "model/sidebar.h"
#include "ui/popup_menu.h"

// Implemented by the app. All calls arrive on the UI thread.
struct MainWindowListener {
    virtual void on_navigate_typed(const std::wstring& text) = 0;   // Enter in the address bar
    virtual void on_back() = 0;
    virtual void on_forward() = 0;
    virtual void on_up() = 0;
    virtual void on_refresh() = 0;
    virtual void on_toggle_pin() = 0;                               // ☆/★ button
    virtual void on_sidebar_activate(size_t item) = 0;              // sidebar item clicked
    virtual void on_sidebar_context(size_t item, POINT screen) = 0; // item right-clicked / menu key
    virtual void on_activate_row(size_t index) = 0;                 // row double-clicked, or Enter
    virtual void on_list_context(int row, POINT screen) = 0;        // row right-clicked / menu key (-1: empty space)
    virtual void on_list_click(int row, bool ctrl, bool shift) = 0; // row clicked (-1: empty space)
    virtual void on_select_all() = 0;                               // Ctrl+A in the list
    virtual void on_list_move(size_t row, bool ctrl, bool shift) = 0; // arrows, PgUp/PgDn, Home/End
    virtual void on_list_space(bool ctrl) = 0;                      // Space / Ctrl+Space
    virtual void on_list_type(wchar_t ch, uint32_t time_ms) = 0;    // a letter typed (type-to-find)
    virtual void on_app_message(UINT msg, WPARAM wp, LPARAM lp) = 0; // WM_APP..0xBFFF (e.g. loader results)
    virtual void on_timer(UINT_PTR id) = 0;
    virtual void on_closing() = 0;                                  // window is being destroyed

protected:
    ~MainWindowListener() = default;
};

HWND main_window_create(HINSTANCE inst, MainWindowListener* listener, const FolderModel* model,
                        const SidebarModel* sidebar, int show);

// Keyboard shortcuts that work anywhere in the window. Call for every message in the
// message loop before TranslateMessage/DispatchMessage; returns true if it was handled.
bool main_window_pretranslate(HWND main, MSG* msg);

void main_window_model_changed(HWND main, bool new_folder);

// Shows a popup menu at `screen` and waits: the id chosen, or 0 if dismissed (ui/popup_menu).
int main_window_show_menu(HWND main, POINT screen, const std::vector<MenuCommand>& commands);

// Asks an OK / Cancel question (a Windows message box). True for OK.
bool main_window_confirm(HWND main, const std::wstring& question);
// Only the selection or focus changed. `reveal_focus`: scroll the focused row into view.
void main_window_selection_changed(HWND main, bool reveal_focus);
void main_window_sidebar_changed(HWND main);
void main_window_set_address(HWND main, const std::wstring& path);
void main_window_set_nav_state(HWND main, bool can_back, bool can_forward, bool can_up);
void main_window_set_pin_state(HWND main, bool enabled, bool pinned);   // ☆ (not pinned) / ★ (pinned)
void main_window_set_status(HWND main, const std::wstring& text);
void main_window_set_title(HWND main, const std::wstring& folder_name);
