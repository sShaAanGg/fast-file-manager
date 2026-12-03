#pragma once
// Navigation (decision 0009): which folder is shown, back/forward history, and which loader
// result is still wanted. Pure logic: it never talks to the loader or the window. Instead it
// returns a LoadRequest for the app to send, and a NavOutcome saying what a result changed.
// No window code (decision 0003, rule 2). UI thread only.

#include <windows.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "fs/dir_list.h"
#include "model/folder_model.h"

// What the app should ask the loader for.
struct LoadRequest {
    uint64_t generation = 0;   // pass back in the FolderLoad; older generations are stale
    std::wstring path;         // folder to list; for a WSL home: the distro's root
    std::wstring wsl_distro;   // non-empty: first find this distro's home folder (decision 0006)
    uint32_t wsl_uid = 0;      // ...for this Linux user
};

// One listed folder, produced by the loader thread and applied on the UI thread.
struct FolderLoad {
    uint64_t generation = 0;
    std::wstring path;                // for a WSL-home request: the resolved home (or the root, on failure)
    std::wstring wsl_home_distro;     // set for a WSL-home request
    std::vector<FileEntry> entries;   // sorted (sort_entries)
    DWORD error = ERROR_SUCCESS;
    bool is_final = true;             // always true for now; reserved for chunked delivery (0002)
    double list_ms = 0;
    double sort_ms = 0;
};

struct Navigator {
    FolderModel model;
    History history;
    uint64_t generation = 0;            // incremented by every navigation (decision 0002)
    NavKind pending_kind = NavKind::New;
};

// Starts a navigation to `raw_path` (normalized here). Returns false, changing nothing, if it
// isn't a valid path. The current folder stays shown until navigator_apply gets the result.
bool navigator_go(Navigator& nav, const std::wstring& raw_path, NavKind kind, LoadRequest& out);

// Starts a navigation to a WSL distro's home folder, which the loader must find first.
void navigator_go_wsl_home(Navigator& nav, const std::wstring& root, const std::wstring& distro, uint32_t uid,
                           LoadRequest& out);

// Each returns false (and changes nothing) when there is nowhere to go.
bool navigator_back(Navigator& nav, LoadRequest& out);
bool navigator_forward(Navigator& nav, LoadRequest& out);
bool navigator_up(Navigator& nav, LoadRequest& out);
bool navigator_refresh(Navigator& nav, LoadRequest& out);

// What applying a loader result changed. Facts only; the app decides what to do about them.
struct NavOutcome {
    enum Kind {
        Stale,    // an older navigation's result: ignored, nothing changed
        Loaded,   // the folder is now shown
        Failed,   // it couldn't be listed (see kept_folder)
    } kind = Stale;
    bool list_changed = false;              // the file list must be redrawn
    bool new_folder = false;                // ...showing a different folder (scroll back to the top)
    bool kept_folder = false;               // Failed: the previous folder is still shown
    std::wstring resolved_wsl_home_distro;  // Loaded: a WSL home folder was found for this distro
};

// Applies a result from the loader. Takes the entries out of `load`.
// The selection of the new folder follows Explorer:
//   - a refresh (F5) keeps the same names selected and the same one focused;
//   - arriving in the folder that contains the previous one (Up, or Back after opening a
//     subfolder) selects and focuses the folder you came from;
//   - otherwise nothing is selected.
NavOutcome navigator_apply(Navigator& nav, FolderLoad& load);

// The "Loading…" delay passed. Returns true if a navigation is still in flight, in which case
// the model now shows the loading indicator.
bool navigator_loading_timeout(Navigator& nav);

// The entry at `index` of the folder shown, or null.
const FileEntry* navigator_entry(const Navigator& nav, size_t index);
