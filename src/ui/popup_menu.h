#pragma once
// Popup (context) menu drawn with Direct2D (decision 0004: native menus can't follow the dark
// theme without undocumented APIs). A top-level popup window owned by `owner` (decision 0005).

#include <windows.h>

#include <string>
#include <vector>

// Shows `items` at `screen_pt` and waits, like TrackPopupMenu: returns the chosen index, or -1
// if the menu was dismissed (Esc, click outside, app deactivated). Keyboard: ↑ ↓ Enter Esc.
int popup_menu_show(HWND owner, POINT screen_pt, const std::vector<std::wstring>& items);
