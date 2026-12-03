#pragma once
// What the file manager is showing, independent of how it is drawn.
// No window code here (decision 0003, rule 2). Changed only on the UI thread (rule 4).

#include <windows.h>

#include <string>
#include <vector>

#include "fs/dir_list.h"
#include "model/selection.h"

enum class FolderState {
    Empty,    // nothing loaded yet
    Loaded,   // `entries` holds the folder at `path`
    Error,    // the first folder failed to load; see `error`, `error_path`
};

struct FolderModel {
    std::wstring path;                 // folder being shown (normalized); empty before the first load
    std::vector<FileEntry> entries;    // sorted with sort_entries()
    Selection selection;               // selected rows and the focused row, indexes into `entries`
    FolderState state = FolderState::Empty;
    DWORD error = 0;                   // when state == Error
    std::wstring error_path;           // when state == Error

    bool loading = false;              // a navigation is in flight
    bool show_loading = false;         // ...and has taken long enough to show "Loading…"
};

// Back/forward stacks of normalized paths (most recent at the back).
struct History {
    std::vector<std::wstring> back;
    std::vector<std::wstring> forward;
};

enum class NavKind { New, Back, Forward, Refresh };

// Updates the history once a navigation from `from` to `to` has succeeded.
// New: push `from` on back, clear forward. Back/Forward: move between the stacks.
// Refresh: no change.
void history_commit(History& h, const std::wstring& from, const std::wstring& to, NavKind kind);

// Folders first, then by name the way Explorer sorts: case-insensitive, in the
// user's locale, with digits compared as numbers ("file2" before "file10").
void sort_entries(std::vector<FileEntry>& entries);
