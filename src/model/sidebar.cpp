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

void sidebar_build(SidebarModel& model, const PinnedFolders& pins, const std::vector<SidebarDistro>& distros,
                   const std::wstring& current_path) {
    model.items.clear();
    model.items.push_back({ SidebarItemKind::Heading, L"Pinned", L"", 0, 0 });
    for (size_t i = 0; i < pins.paths.size(); i++)
        model.items.push_back({ SidebarItemKind::Pinned, path_display_name(pins.paths[i]), pins.paths[i], i, 0 });

    if (!distros.empty()) {
        model.items.push_back({ SidebarItemKind::Heading, L"WSL", L"", 0, 0 });
        for (size_t i = 0; i < distros.size(); i++) {
            const SidebarDistro& d = distros[i];
            model.items.push_back({ SidebarItemKind::WslRoot, d.name, d.root, i, 0 });
            model.items.push_back({ SidebarItemKind::WslHome, L"Home", d.home, i, 1 });
        }
    }
    sidebar_set_current(model, current_path);
}

void sidebar_set_current(SidebarModel& model, const std::wstring& path) {
    model.current = -1;
    if (path.empty()) return;
    for (size_t i = 0; i < model.items.size(); i++) {
        if (!model.items[i].path.empty() && path_equal(model.items[i].path, path)) {
            model.current = (int)i;
            return;
        }
    }
}
