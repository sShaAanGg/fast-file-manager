#include "model/sidebar.h"

#include <wctype.h>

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

void pins_parse(const std::wstring& text, PinnedFolders& pins) {
    pins.paths.clear();
    size_t start = (!text.empty() && text[0] == L'﻿') ? 1 : 0;   // UTF-8 BOM (Notepad), decoded
    while (start < text.size()) {
        size_t end = text.find(L'\n', start);
        if (end == std::wstring::npos) end = text.size();
        std::wstring line = text.substr(start, end - start);
        start = end + 1;
        while (!line.empty() && iswspace(line.back())) line.pop_back();   // includes the '\r' of CRLF
        // Only absolute paths (drive or UNC): a stray relative line would otherwise resolve
        // against the current directory.
        const bool absolute = line.size() >= 3 && (line[1] == L':' || (line[0] == L'\\' && line[1] == L'\\'));
        std::wstring norm;
        if (absolute && path_normalize(line, norm) && !pins_contains(pins, norm)) pins.paths.push_back(norm);
    }
}

std::wstring pins_format(const PinnedFolders& pins) {
    std::wstring text;
    for (const std::wstring& p : pins.paths) text += p + L"\r\n";
    return text;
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

int sidebar_step(const SidebarModel& model, int from, int delta) {
    const int n = (int)model.items.size();
    auto usable = [&](int i) { return model.items[i].kind != SidebarItemKind::Heading; };
    int first = -1, last = -1;
    for (int i = 0; i < n; i++) {
        if (!usable(i)) continue;
        if (first < 0) first = i;
        last = i;
    }
    if (first < 0) return -1;
    if (from < 0 || from >= n) return first;

    if (delta == 0) {   // the item itself, or the nearest one after it (else before it)
        for (int i = from; i < n; i++) if (usable(i)) return i;
        return last;
    }
    const int dir = delta > 0 ? 1 : -1;
    int at = from, left = delta > 0 ? delta : -delta;
    for (int i = from + dir; i >= 0 && i < n && left > 0; i += dir) {
        if (!usable(i)) continue;
        at = i;
        left--;
    }
    return usable(at) ? at : sidebar_step(model, from, 0);
}
