#pragma once
// Places (decision 0009): the pinned folders, the WSL distros and the sidebar built from them.
// Pure logic: the app reads pinned.txt and the distro list (platform/) and passes them in,
// and opens what places_target returns. No window code (decision 0003, rule 2).

#include <stdint.h>

#include <string>
#include <vector>

#include "model/sidebar.h"

struct Places {
    PinnedFolders pins;                  // saved in pinned.txt (decision 0006)
    std::vector<SidebarDistro> distros;  // from the registry; home folders filled in lazily
    SidebarModel sidebar;                // rebuilt by every function below that changes the above
};

// What clicking a sidebar item opens.
struct PlaceTarget {
    std::wstring path;      // the folder; for an unresolved WSL home: the distro's root
    bool wsl_home = false;  // true: the home folder must be found first (navigator_go_wsl_home)
    std::wstring distro;    // ...of this distro
    uint32_t uid = 0;       // ...for this Linux user
};

// The target of sidebar item `item`. False for headings and out-of-range items.
bool places_target(const Places& p, size_t item, PlaceTarget& out);

// Replaces the distro list (e.g. after F5). Home folders already found this session are kept
// for distros whose name and default user are unchanged.
void places_set_distros(Places& p, std::vector<SidebarDistro> fresh);

// The loader found `distro`'s home folder.
void places_wsl_home_resolved(Places& p, const std::wstring& distro, const std::wstring& home);

// Pins `path`, or unpins it if pinned. Returns true if it is now pinned.
bool places_toggle_pin(Places& p, const std::wstring& path);

// Unpins sidebar item `item` if it is a pinned folder; `unpinned` gets its path.
bool places_unpin_item(Places& p, size_t item, std::wstring& unpinned);

bool places_is_pinned(const Places& p, const std::wstring& path);

// Highlights the sidebar item showing `path` (none if empty or not in the sidebar).
void places_set_current(Places& p, const std::wstring& path);

// Rebuilds the sidebar from the pins and distros (after loading the pins at startup).
void places_rebuild(Places& p);
