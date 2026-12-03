#include "model/places.h"

void places_rebuild(Places& p) {
    // The highlight is re-applied with places_set_current once the app syncs the screen.
    sidebar_build(p.sidebar, p.pins, p.distros, std::wstring());
}

bool places_target(const Places& p, size_t item, PlaceTarget& out) {
    if (item >= p.sidebar.items.size()) return false;
    const SidebarItem& it = p.sidebar.items[item];
    out = PlaceTarget();
    switch (it.kind) {
    case SidebarItemKind::Pinned:
    case SidebarItemKind::WslRoot:
        out.path = it.path;
        return !out.path.empty();
    case SidebarItemKind::WslHome: {
        if (it.index >= p.distros.size()) return false;
        const SidebarDistro& d = p.distros[it.index];
        if (!d.home.empty()) {   // found earlier this session: open it directly
            out.path = d.home;
            return true;
        }
        out.path = d.root;
        out.wsl_home = true;
        out.distro = d.name;
        out.uid = d.default_uid;
        return true;
    }
    case SidebarItemKind::Heading:
        break;
    }
    return false;
}

void places_set_distros(Places& p, std::vector<SidebarDistro> fresh) {
    for (SidebarDistro& d : fresh)
        for (const SidebarDistro& old : p.distros)
            if (old.name == d.name && old.default_uid == d.default_uid) d.home = old.home;
    p.distros.swap(fresh);
    places_rebuild(p);
}

void places_wsl_home_resolved(Places& p, const std::wstring& distro, const std::wstring& home) {
    for (SidebarDistro& d : p.distros)
        if (d.name == distro) d.home = home;
    places_rebuild(p);
}

bool places_toggle_pin(Places& p, const std::wstring& path) {
    const bool pinned = pins_toggle(p.pins, path);
    places_rebuild(p);
    return pinned;
}

bool places_unpin_item(Places& p, size_t item, std::wstring& unpinned) {
    if (item >= p.sidebar.items.size() || p.sidebar.items[item].kind != SidebarItemKind::Pinned) return false;
    const size_t i = p.sidebar.items[item].index;
    if (i >= p.pins.paths.size()) return false;
    unpinned = p.pins.paths[i];
    p.pins.paths.erase(p.pins.paths.begin() + i);
    places_rebuild(p);
    return true;
}

bool places_is_pinned(const Places& p, const std::wstring& path) { return pins_contains(p.pins, path); }

void places_set_current(Places& p, const std::wstring& path) { sidebar_set_current(p.sidebar, path); }
