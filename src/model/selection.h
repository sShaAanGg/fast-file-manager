#pragma once
// Which rows of the folder shown are selected, and which row has the focus (the keyboard
// cursor, drawn as a focus rectangle). Selection and focus are separate, as in Explorer:
// Ctrl+click moves the focus without changing what else is selected.
// No window code (decision 0003, rule 2). Rows are indexes into FolderModel::entries.

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "fs/dir_list.h"

struct Selection {
    std::vector<uint8_t> selected;   // one flag per entry (0 / 1)
    size_t count = 0;                // number of flags set
    int focus = -1;                  // focused row, or -1
    int anchor = -1;                 // where a Shift range starts, or -1
};

// For a freshly loaded folder of `n` entries: nothing selected, no focus.
void selection_reset(Selection& s, size_t n);

inline bool selection_is_selected(const Selection& s, size_t row) {
    return row < s.selected.size() && s.selected[row] != 0;
}

// Plain click on a row: only that row is selected; it gets the focus and becomes the anchor.
void selection_click(Selection& s, size_t row);

// Ctrl+click: toggles the row, keeping the rest; it gets the focus and becomes the anchor.
void selection_toggle(Selection& s, size_t row);

// Shift+click: selects the rows from the anchor to `row` (from `row` alone if there is no
// anchor). With `keep_others` (Ctrl+Shift+click), adds them to the current selection instead of
// replacing it. The focus moves to `row`; the anchor stays, so the range can be adjusted.
void selection_extend(Selection& s, size_t row, bool keep_others);

// Ctrl+A. The focus and anchor are kept.
void selection_select_all(Selection& s);

// Click on empty space: nothing selected. The focus is kept.
void selection_clear(Selection& s);

// A mouse click as Explorer interprets it: `row` is the row clicked, or -1 for empty space.
//   click: select only it        Ctrl: toggle it         Shift: range from the anchor
//   Ctrl+Shift: add the range    empty space: clear (unless Ctrl or Shift is held)
// (Explorer applies a plain click on an already-selected row on mouse-up, so the selection can
// be dragged; without drag and drop yet, we apply every click on mouse-down.)
void selection_click_with_keys(Selection& s, int row, bool ctrl, bool shift);

// Right-click (or the menu key) on `row`, before showing its menu, as Explorer does: a row that
// isn't selected becomes the only selection; a selected row keeps the whole selection, so the
// menu acts on all of it. -1 (empty space) clears the selection. The row gets the focus.
void selection_context_click(Selection& s, int row);

// The keys that move the focus in the list.
enum class NavKey { Up, Down, PageUp, PageDown, Home, End };

// Where `key` moves the focus among `n` rows; `page_rows` is how many rows fit in the view.
// With no focus yet, every key goes to the first row (End to the last). Returns -1 if n == 0.
int selection_key_target(int focus, size_t n, NavKey key, int page_rows);

// The focus moves to `row` by keyboard, as in Explorer:
//   plain: select only it       Ctrl: move the focus, change nothing else
//   Shift: range from the anchor (Ctrl+Shift: added to the selection)
void selection_move(Selection& s, size_t row, bool ctrl, bool shift);

// Space: selects the focused row only. Ctrl+Space: toggles it.
void selection_space(Selection& s, bool ctrl);

// Type-to-find: typing letters jumps to the next name that starts with them. Letters typed
// within kTypeAheadMs of each other build one prefix; typing the same letter again cycles
// through the names that start with it.
constexpr uint32_t kTypeAheadMs = 1000;

struct TypeAhead {
    std::wstring prefix;
    uint64_t last_ms = 0;
};

// Adds the character `ch` typed at time `now_ms` and returns the row to focus, or -1 if no name
// matches (the prefix is kept, so the next letter can still match). Case-insensitive.
int type_ahead(TypeAhead& t, wchar_t ch, uint64_t now_ms, const std::vector<FileEntry>& entries, int focus);

// Names of the selected entries and of the focused one, to restore after a reload.
struct SelectionNames {
    std::vector<std::wstring> selected;
    std::wstring focus;
};

SelectionNames selection_names(const Selection& s, const std::vector<FileEntry>& entries);

// Selects the entries whose names are in `names` (exact match: the listing spells them the same
// way each time) and focuses the one named `names.focus`. Names that no longer exist are skipped.
// `s` must already be reset for `entries`.
void selection_restore(Selection& s, const std::vector<FileEntry>& entries, const SelectionNames& names);
