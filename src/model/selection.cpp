#include "model/selection.h"

#include <windows.h>

#include <algorithm>
#include <unordered_set>

static void set_row(Selection& s, size_t row, bool on) {
    if (row >= s.selected.size() || (s.selected[row] != 0) == on) return;
    s.selected[row] = on ? 1 : 0;
    if (on) s.count++;
    else s.count--;
}

void selection_reset(Selection& s, size_t n) {
    s.selected.assign(n, 0);
    s.count = 0;
    s.focus = -1;
    s.anchor = -1;
}

void selection_clear(Selection& s) {
    std::fill(s.selected.begin(), s.selected.end(), 0);
    s.count = 0;
}

void selection_click(Selection& s, size_t row) {
    if (row >= s.selected.size()) return;
    selection_clear(s);
    set_row(s, row, true);
    s.focus = s.anchor = (int)row;
}

void selection_toggle(Selection& s, size_t row) {
    if (row >= s.selected.size()) return;
    set_row(s, row, !selection_is_selected(s, row));
    s.focus = s.anchor = (int)row;
}

void selection_extend(Selection& s, size_t row, bool keep_others) {
    if (row >= s.selected.size()) return;
    if (s.anchor < 0 || (size_t)s.anchor >= s.selected.size()) s.anchor = (int)row;
    if (!keep_others) selection_clear(s);
    const size_t lo = std::min((size_t)s.anchor, row), hi = std::max((size_t)s.anchor, row);
    for (size_t i = lo; i <= hi; i++) set_row(s, i, true);
    s.focus = (int)row;
}

void selection_select_all(Selection& s) {
    std::fill(s.selected.begin(), s.selected.end(), 1);
    s.count = s.selected.size();
}

void selection_click_with_keys(Selection& s, int row, bool ctrl, bool shift) {
    if (row < 0 || (size_t)row >= s.selected.size()) {
        if (!ctrl && !shift) selection_clear(s);
        return;
    }
    if (shift) selection_extend(s, (size_t)row, ctrl);
    else if (ctrl) selection_toggle(s, (size_t)row);
    else selection_click(s, (size_t)row);
}

void selection_context_click(Selection& s, int row) {
    if (row < 0 || (size_t)row >= s.selected.size()) {
        selection_clear(s);
        return;
    }
    if (!selection_is_selected(s, (size_t)row)) selection_click(s, (size_t)row);
    else s.focus = row;
}

int selection_key_target(int focus, size_t n, NavKey key, int page_rows) {
    if (n == 0) return -1;
    const int last = (int)n - 1;
    const int page = std::max(1, page_rows - 1);   // keep one row of context, like Explorer
    if (focus < 0 || focus > last) return key == NavKey::End ? last : 0;
    switch (key) {
    case NavKey::Up:       return std::max(0, focus - 1);
    case NavKey::Down:     return std::min(last, focus + 1);
    case NavKey::PageUp:   return std::max(0, focus - page);
    case NavKey::PageDown: return std::min(last, focus + page);
    case NavKey::Home:     return 0;
    case NavKey::End:      return last;
    }
    return focus;
}

void selection_move(Selection& s, size_t row, bool ctrl, bool shift) {
    if (row >= s.selected.size()) return;
    if (shift) selection_extend(s, row, ctrl);
    else if (ctrl) s.focus = s.anchor = (int)row;
    else selection_click(s, row);
}

void selection_space(Selection& s, bool ctrl) {
    if (s.focus < 0 || (size_t)s.focus >= s.selected.size()) return;
    if (ctrl) selection_toggle(s, (size_t)s.focus);
    else selection_click(s, (size_t)s.focus);
}

static bool starts_with_ci(const std::wstring& name, const std::wstring& prefix) {
    return name.size() >= prefix.size() &&
           CompareStringOrdinal(name.c_str(), (int)prefix.size(), prefix.c_str(), (int)prefix.size(), TRUE) == CSTR_EQUAL;
}

int type_ahead(TypeAhead& t, wchar_t ch, uint64_t now_ms, const std::vector<FileEntry>& entries, int focus) {
    if (t.prefix.empty() || now_ms - t.last_ms > kTypeAheadMs) t.prefix.clear();
    t.last_ms = now_ms;
    t.prefix += ch;
    const size_t n = entries.size();
    if (n == 0) return -1;

    // "aaa" typed quickly means "the next name starting with a", not "a name starting with aaa".
    const bool same_letter = std::all_of(t.prefix.begin(), t.prefix.end(), [&](wchar_t c) {
        return CompareStringOrdinal(&c, 1, &t.prefix[0], 1, TRUE) == CSTR_EQUAL;
    });
    const std::wstring wanted = same_letter ? t.prefix.substr(0, 1) : t.prefix;

    // A new search starts after the focused row; a longer prefix may still match the focused row.
    const size_t start = focus < 0 ? 0 : (size_t)focus + (t.prefix.size() == 1 || same_letter ? 1 : 0);
    for (size_t k = 0; k < n; k++) {
        const size_t i = (start + k) % n;
        if (starts_with_ci(entries[i].name, wanted)) return (int)i;
    }
    return -1;
}

SelectionNames selection_names(const Selection& s, const std::vector<FileEntry>& entries) {
    SelectionNames names;
    const size_t n = std::min(s.selected.size(), entries.size());
    names.selected.reserve(s.count);
    for (size_t i = 0; i < n; i++)
        if (s.selected[i]) names.selected.push_back(entries[i].name);
    if (s.focus >= 0 && (size_t)s.focus < entries.size()) names.focus = entries[s.focus].name;
    return names;
}

void selection_restore(Selection& s, const std::vector<FileEntry>& entries, const SelectionNames& names) {
    if (names.selected.empty() && names.focus.empty()) return;
    const std::unordered_set<std::wstring> wanted(names.selected.begin(), names.selected.end());
    const size_t n = std::min(s.selected.size(), entries.size());
    for (size_t i = 0; i < n; i++) {
        if (!wanted.empty() && wanted.count(entries[i].name)) set_row(s, i, true);
        if (!names.focus.empty() && entries[i].name == names.focus) s.focus = s.anchor = (int)i;
    }
}
