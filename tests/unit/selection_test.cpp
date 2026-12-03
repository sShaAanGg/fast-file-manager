// model/selection: clicks with Ctrl/Shift, select all, clear, and restoring by name.

#include "model/selection.h"

#include "test.h"

// "0110" -> rows 1 and 2 selected.
static std::string flags(const Selection& s) {
    std::string out;
    for (uint8_t f : s.selected) out += f ? '1' : '0';
    return out;
}

static std::vector<FileEntry> entries(std::initializer_list<const wchar_t*> names) {
    std::vector<FileEntry> out;
    for (const wchar_t* n : names) out.push_back(FileEntry{ n, 0, 0, 0 });
    return out;
}

TEST(selection_reset_selects_nothing) {
    Selection s;
    s.focus = 3;
    selection_reset(s, 5);
    CHECK_EQ(flags(s), "00000");
    CHECK_EQ(s.count, (size_t)0);
    CHECK_EQ(s.focus, -1);
    CHECK_EQ(s.anchor, -1);
}

TEST(selection_click_selects_only_that_row) {
    Selection s;
    selection_reset(s, 5);
    selection_click_with_keys(s, 1, false, false);
    selection_click_with_keys(s, 3, false, false);
    CHECK_EQ(flags(s), "00010");
    CHECK_EQ(s.count, (size_t)1);
    CHECK_EQ(s.focus, 3);
    CHECK_EQ(s.anchor, 3);
}

TEST(selection_ctrl_click_toggles_and_moves_the_focus) {
    Selection s;
    selection_reset(s, 5);
    selection_click_with_keys(s, 1, false, false);
    selection_click_with_keys(s, 3, true, false);
    CHECK_EQ(flags(s), "01010");
    CHECK_EQ(s.count, (size_t)2);
    CHECK_EQ(s.focus, 3);
    selection_click_with_keys(s, 1, true, false);   // toggles off; the focus still moves there
    CHECK_EQ(flags(s), "00010");
    CHECK_EQ(s.count, (size_t)1);
    CHECK_EQ(s.focus, 1);
}

TEST(selection_shift_click_selects_a_range_from_the_anchor) {
    Selection s;
    selection_reset(s, 7);
    selection_click_with_keys(s, 2, false, false);
    selection_click_with_keys(s, 5, false, true);
    CHECK_EQ(flags(s), "0011110");
    CHECK_EQ(s.count, (size_t)4);
    CHECK_EQ(s.focus, 5);
    CHECK_EQ(s.anchor, 2);
    selection_click_with_keys(s, 0, false, true);   // the anchor stays: the range flips direction
    CHECK_EQ(flags(s), "1110000");
    CHECK_EQ(s.count, (size_t)3);
}

TEST(selection_ctrl_shift_click_adds_a_range) {
    Selection s;
    selection_reset(s, 8);
    selection_click_with_keys(s, 0, false, false);
    selection_click_with_keys(s, 4, true, false);   // anchor 4
    selection_click_with_keys(s, 6, true, true);
    CHECK_EQ(flags(s), "10001110");
    CHECK_EQ(s.count, (size_t)4);
}

TEST(selection_shift_click_without_an_anchor_selects_the_row) {
    Selection s;
    selection_reset(s, 4);
    selection_click_with_keys(s, 2, false, true);
    CHECK_EQ(flags(s), "0010");
    CHECK_EQ(s.anchor, 2);
}

TEST(selection_click_on_empty_space_clears_but_keeps_the_focus) {
    Selection s;
    selection_reset(s, 4);
    selection_click_with_keys(s, 1, false, false);
    selection_click_with_keys(s, 2, true, false);
    selection_click_with_keys(s, -1, true, false);   // Ctrl held: nothing happens
    CHECK_EQ(s.count, (size_t)2);
    selection_click_with_keys(s, -1, false, false);
    CHECK_EQ(flags(s), "0000");
    CHECK_EQ(s.count, (size_t)0);
    CHECK_EQ(s.focus, 2);
}

TEST(selection_select_all_and_out_of_range_rows) {
    Selection s;
    selection_reset(s, 3);
    selection_select_all(s);
    CHECK_EQ(flags(s), "111");
    CHECK_EQ(s.count, (size_t)3);
    selection_click_with_keys(s, 3, false, false);   // past the end: treated as empty space
    CHECK_EQ(s.count, (size_t)0);

    Selection empty;
    selection_reset(empty, 0);
    selection_select_all(empty);
    selection_click_with_keys(empty, 0, false, true);
    CHECK_EQ(empty.count, (size_t)0);
}

TEST(selection_names_and_restore_by_name) {
    std::vector<FileEntry> before = entries({ L"a", L"b", L"c", L"d" });
    Selection s;
    selection_reset(s, before.size());
    selection_click_with_keys(s, 1, false, false);
    selection_click_with_keys(s, 3, true, false);
    SelectionNames names = selection_names(s, before);
    CHECK(names.selected == (std::vector<std::wstring>{ L"b", L"d" }));
    CHECK_EQ(names.focus, L"d");

    // After a reload: "a" was deleted, "bb" created, "d" kept.
    std::vector<FileEntry> after = entries({ L"b", L"bb", L"c", L"d" });
    Selection r;
    selection_reset(r, after.size());
    selection_restore(r, after, names);
    CHECK_EQ(flags(r), "1001");
    CHECK_EQ(r.count, (size_t)2);
    CHECK_EQ(r.focus, 3);
    CHECK_EQ(r.anchor, 3);
}

TEST(selection_restore_is_exact_about_names) {
    SelectionNames names;
    names.selected = { L"Readme" };
    std::vector<FileEntry> after = entries({ L"README", L"Readme" });   // possible in WSL
    Selection r;
    selection_reset(r, after.size());
    selection_restore(r, after, names);
    CHECK_EQ(flags(r), "01");
    CHECK_EQ(r.focus, -1);
}

TEST(selection_key_target_moves_and_clamps) {
    CHECK_EQ(selection_key_target(3, 10, NavKey::Down, 5), 4);
    CHECK_EQ(selection_key_target(9, 10, NavKey::Down, 5), 9);
    CHECK_EQ(selection_key_target(0, 10, NavKey::Up, 5), 0);
    CHECK_EQ(selection_key_target(2, 10, NavKey::PageDown, 5), 6);   // a page keeps one row of context
    CHECK_EQ(selection_key_target(8, 10, NavKey::PageDown, 5), 9);
    CHECK_EQ(selection_key_target(3, 10, NavKey::PageUp, 5), 0);
    CHECK_EQ(selection_key_target(4, 10, NavKey::Home, 5), 0);
    CHECK_EQ(selection_key_target(4, 10, NavKey::End, 5), 9);
    CHECK_EQ(selection_key_target(4, 10, NavKey::PageDown, 1), 5);   // a one-row view still moves
}

TEST(selection_key_target_without_focus_or_rows) {
    CHECK_EQ(selection_key_target(-1, 10, NavKey::Down, 5), 0);
    CHECK_EQ(selection_key_target(-1, 10, NavKey::Up, 5), 0);
    CHECK_EQ(selection_key_target(-1, 10, NavKey::End, 5), 9);
    CHECK_EQ(selection_key_target(-1, 0, NavKey::Down, 5), -1);
}

TEST(selection_move_plain_ctrl_and_shift) {
    Selection s;
    selection_reset(s, 6);
    selection_move(s, 1, false, false);
    CHECK_EQ(flags(s), "010000");
    selection_move(s, 3, true, false);      // Ctrl: focus only
    CHECK_EQ(flags(s), "010000");
    CHECK_EQ(s.focus, 3);
    selection_space(s, true);               // Ctrl+Space adds the focused row
    CHECK_EQ(flags(s), "010100");
    selection_move(s, 5, false, true);      // Shift: range from the anchor (3), replacing
    CHECK_EQ(flags(s), "000111");
    CHECK_EQ(s.focus, 5);
    selection_space(s, false);              // Space: only the focused row
    CHECK_EQ(flags(s), "000001");
}

TEST(type_ahead_finds_by_prefix_ignoring_case) {
    std::vector<FileEntry> e = entries({ L"alpha", L"Beta", L"bravo", L"charlie" });
    TypeAhead t;
    CHECK_EQ(type_ahead(t, L'b', 1000, e, -1), 1);
    CHECK_EQ(type_ahead(t, L'R', 1200, e, 1), 2);     // "br": continues the prefix
    CHECK_EQ(type_ahead(t, L'c', 3000, e, 2), 3);     // after the pause: a new search
    CHECK_EQ(type_ahead(t, L'z', 5000, e, 3), -1);
    CHECK_EQ(type_ahead(t, L'a', 5100, e, 3), -1);    // "za": the prefix is kept, still no match
}

TEST(type_ahead_repeated_letter_cycles) {
    std::vector<FileEntry> e = entries({ L"bin", L"boot", L"dev", L"Books" });
    TypeAhead t;
    CHECK_EQ(type_ahead(t, L'b', 0, e, -1), 0);
    CHECK_EQ(type_ahead(t, L'b', 100, e, 0), 1);
    CHECK_EQ(type_ahead(t, L'B', 200, e, 1), 3);
    CHECK_EQ(type_ahead(t, L'b', 300, e, 3), 0);      // wraps around
}

TEST(type_ahead_longer_prefix_can_keep_the_focused_row) {
    std::vector<FileEntry> e = entries({ L"src", L"system", L"sys32" });
    TypeAhead t;
    CHECK_EQ(type_ahead(t, L's', 0, e, -1), 0);
    CHECK_EQ(type_ahead(t, L'y', 100, e, 0), 1);
    CHECK_EQ(type_ahead(t, L's', 200, e, 1), 1);      // "sys" still matches "system": stay
}
