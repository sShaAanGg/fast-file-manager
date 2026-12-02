#include "model/sidebar.h"

#include <algorithm>

#include "fs/path.h"

bool pins_contains(const PinnedFolders& pins, const std::wstring& path) {
    return std::any_of(pins.paths.begin(), pins.paths.end(),
                       [&](const std::wstring& p) { return path_equal(p, path); });
}

bool pins_toggle(PinnedFolders& pins, const std::wstring& path) {
    auto it = std::find_if(pins.paths.begin(), pins.paths.end(),
                           [&](const std::wstring& p) { return path_equal(p, path); });
    if (it != pins.paths.end()) {
        pins.paths.erase(it);
        return false;
    }
    pins.paths.push_back(path);
    return true;
}
