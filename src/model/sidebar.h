#pragma once
// Sidebar data (decision 0006). No window code (decision 0003).
//
// A flat list of items: a "Pinned" heading with the user's pinned folders, then a "WSL"
// heading with, per distro, its root and its home folder.

#include <stdint.h>

#include <string>
#include <vector>

struct PinnedFolders {
    std::vector<std::wstring> paths;   // normalized, in display order
};

// Uses path_equal(): case-insensitive, except inside WSL distros.
bool pins_contains(const PinnedFolders& pins, const std::wstring& path);

// Pins `path` (appended at the end) or unpins it if already pinned. Returns true if it is now pinned.
bool pins_toggle(PinnedFolders& pins, const std::wstring& path);

// The text of pinned.txt (decision 0006), one path per line, already decoded from UTF-8.
// Keeps absolute paths (drive or UNC) only, normalized, in file order, without duplicates.
// Skips blank and relative lines; tolerates a leading byte-order mark and CRLF line ends.
// Empty text gives no pins. (Reading and writing the file is app/pins_file's job.)
void pins_parse(const std::wstring& text, PinnedFolders& pins);

// The text to save in pinned.txt: one path per line, each ending in CRLF.
std::wstring pins_format(const PinnedFolders& pins);

// What the sidebar knows about a WSL distro (filled in by the app from platform/wsl).
struct SidebarDistro {
    std::wstring name;        // "Ubuntu"
    uint32_t default_uid = 0;
    std::wstring root;        // \\wsl.localhost\Ubuntu
    std::wstring home;        // resolved lazily on first click; empty until then
};

enum class SidebarItemKind { Heading, Pinned, WslRoot, WslHome };

struct SidebarItem {
    SidebarItemKind kind;
    std::wstring label;
    std::wstring path;        // folder to open; empty for headings and an unresolved WSL home
    size_t index;             // Pinned: index into PinnedFolders::paths; Wsl*: index into the distros
    int indent;               // 0 or 1 (a distro's home sits under its root)
};

struct SidebarModel {
    std::vector<SidebarItem> items;
    int current = -1;         // item showing the current folder, or -1
};

// Rebuilds the items from the pins and distros. Keeps `current` pointing at `current_path`.
void sidebar_build(SidebarModel& model, const PinnedFolders& pins, const std::vector<SidebarDistro>& distros,
                   const std::wstring& current_path);

// Points `current` at the first item whose path equals `path` (or -1).
void sidebar_set_current(SidebarModel& model, const std::wstring& path);

// Keyboard movement over the items, skipping headings: the item `delta` items away from `from`,
// stopping at the first or last one (Home / End: pass a huge delta). `delta` 0 returns `from`
// itself, or the nearest item after it (then before it) if `from` is a heading. With no valid
// `from`, returns the first item. Returns -1 if there are no items.
int sidebar_step(const SidebarModel& model, int from, int delta);
