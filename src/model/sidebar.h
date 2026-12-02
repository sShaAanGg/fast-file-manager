#pragma once
// Sidebar data (decision 0006). No window code (decision 0003).
// For now: the pinned folders. Step 3 adds the WSL section and loading/saving.

#include <string>
#include <vector>

struct PinnedFolders {
    std::vector<std::wstring> paths;   // normalized, in display order
};

// Uses path_equal(): case-insensitive, except inside WSL distros.
bool pins_contains(const PinnedFolders& pins, const std::wstring& path);

// Pins `path` (appended at the end) or unpins it if already pinned. Returns true if it is now pinned.
bool pins_toggle(PinnedFolders& pins, const std::wstring& path);
