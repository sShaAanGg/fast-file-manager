#pragma once
// Popup (context) menu drawn with Direct2D (decision 0004: native menus can't follow the dark
// theme without undocumented APIs). A top-level popup window owned by `owner` (decision 0005).
//
// Menus are built from command lists (decision 0007), so items from elsewhere (e.g. the shell's
// own context menu, later) can sit beside ours.

#include <windows.h>

#include <string>
#include <vector>

struct MenuCommand {
    int id = 0;               // returned when chosen; must be > 0 (0 means "dismissed")
    std::wstring label;
    bool enabled = true;      // disabled items are drawn dimmed and can't be chosen
    bool separator = false;   // a thin line instead of an item (id and label unused)
};

inline MenuCommand menu_separator() {
    MenuCommand c;
    c.separator = true;
    return c;
}

// Shows `commands` at `screen_pt` and waits, like TrackPopupMenu: returns the id of the command
// chosen, or 0 if the menu was dismissed (Esc, click outside, app deactivated).
// Keyboard: ↑ ↓ (skipping separators and disabled items), Enter, Esc.
int popup_menu_show(HWND owner, POINT screen_pt, const std::vector<MenuCommand>& commands);
