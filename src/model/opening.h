#pragma once
// What "open" does with the selection (decision 0007). No window or shell code: the app turns the
// plan into a navigation or launches (app/launcher -> platform/shell_open).

#include <stddef.h>

#include <string>
#include <vector>

#include "model/folder_model.h"

// Above this many files, opening them asks first, as Explorer does.
constexpr size_t kOpenConfirmAbove = 15;

struct OpenPlan {
    enum Kind {
        Nothing,     // nothing selected, or only folders in a multi-item selection
        Navigate,    // a single folder is selected: open it in place
        OpenFiles,   // launch `files` in their default apps
    } kind = Nothing;
    std::wstring folder;                // Navigate: the folder to open
    std::vector<std::wstring> files;    // OpenFiles: absolute paths, in list order
    size_t skipped_folders = 0;         // folders left out of a multi-item selection
    bool needs_confirm = false;         // OpenFiles: more than kOpenConfirmAbove files
};

// The selected entries as absolute paths in the folder shown, in list order. (What a shell
// context menu would need later: decision 0007, "Compatibility with the full Explorer menu".)
std::vector<std::wstring> selected_paths(const FolderModel& m);

// Right-click → Open on the current selection (decision 0007, rule 2): a lone folder opens in
// place; otherwise every selected file opens in its default app and folders are skipped,
// because navigating into one would replace the folder the selection was made in.
OpenPlan plan_open_selection(const FolderModel& m);

// True if exactly one entry is selected and it is a file: *Open with…* applies.
bool selection_is_single_file(const FolderModel& m);
