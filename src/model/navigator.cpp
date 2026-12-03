#include "model/navigator.h"

#include "fs/path.h"

static void begin(Navigator& nav, NavKind kind, LoadRequest& out) {
    nav.generation++;
    nav.pending_kind = kind;
    nav.model.loading = true;
    out = LoadRequest();
    out.generation = nav.generation;
}

// Arriving in `folder` from `from`: if `from` is directly inside it, selects and focuses that entry.
static void select_came_from(FolderModel& m, const std::wstring& folder, const std::wstring& from) {
    std::wstring parent;
    if (from.empty() || !path_parent(from, parent) || !path_equal(parent, folder)) return;
    // Compare as paths: the case the user typed may differ from the listing's (except in WSL).
    for (size_t i = 0; i < m.entries.size(); i++) {
        if (path_equal(path_join(folder, m.entries[i].name), from)) {
            selection_click(m.selection, i);
            return;
        }
    }
}

bool navigator_go(Navigator& nav, const std::wstring& raw_path, NavKind kind, LoadRequest& out) {
    std::wstring path;
    if (!path_normalize(raw_path, path)) return false;
    begin(nav, kind, out);
    out.path.swap(path);
    return true;
}

void navigator_go_wsl_home(Navigator& nav, const std::wstring& root, const std::wstring& distro, uint32_t uid,
                           LoadRequest& out) {
    begin(nav, NavKind::New, out);
    out.path = root;
    out.wsl_distro = distro;
    out.wsl_uid = uid;
}

bool navigator_back(Navigator& nav, LoadRequest& out) {
    if (nav.history.back.empty()) return false;
    const std::wstring target = nav.history.back.back();   // the stacks only change once it loads
    return navigator_go(nav, target, NavKind::Back, out);
}

bool navigator_forward(Navigator& nav, LoadRequest& out) {
    if (nav.history.forward.empty()) return false;
    const std::wstring target = nav.history.forward.back();
    return navigator_go(nav, target, NavKind::Forward, out);
}

bool navigator_up(Navigator& nav, LoadRequest& out) {
    std::wstring parent;
    if (nav.model.path.empty() || !path_parent(nav.model.path, parent)) return false;
    return navigator_go(nav, parent, NavKind::New, out);
}

bool navigator_refresh(Navigator& nav, LoadRequest& out) {
    if (nav.model.path.empty()) return false;
    const std::wstring target = nav.model.path;
    return navigator_go(nav, target, NavKind::Refresh, out);
}

NavOutcome navigator_apply(Navigator& nav, FolderLoad& load) {
    NavOutcome o;
    if (load.generation != nav.generation) return o;   // the user has navigated elsewhere since

    FolderModel& m = nav.model;
    const bool was_showing_loading = m.show_loading;
    m.loading = false;
    m.show_loading = false;

    if (load.error == ERROR_SUCCESS) {
        o.kind = NavOutcome::Loaded;
        o.resolved_wsl_home_distro = load.wsl_home_distro;
        history_commit(nav.history, m.path, load.path, nav.pending_kind);
        o.list_changed = true;
        o.new_folder = nav.pending_kind != NavKind::Refresh || load.path != m.path;

        SelectionNames kept;
        if (!o.new_folder) kept = selection_names(m.selection, m.entries);
        const std::wstring from = m.path;
        m.path = load.path;
        m.entries.swap(load.entries);
        m.state = FolderState::Loaded;
        m.error = 0;
        selection_reset(m.selection, m.entries.size());
        if (!o.new_folder) selection_restore(m.selection, m.entries, kept);
        else select_came_from(m, m.path, from);
        return o;
    }

    o.kind = NavOutcome::Failed;
    if (m.state == FolderState::Loaded) {
        // Keep showing the current folder; only the "Loading…" indicator (if shown) goes away.
        o.kept_folder = true;
        o.list_changed = was_showing_loading;
    } else {
        // Nothing to fall back to: the list shows the error instead.
        m.state = FolderState::Error;
        m.error = load.error;
        m.error_path = load.path;
        m.entries.clear();
        selection_reset(m.selection, 0);
        o.list_changed = true;
        o.new_folder = true;
    }
    return o;
}

bool navigator_loading_timeout(Navigator& nav) {
    if (!nav.model.loading) return false;
    nav.model.show_loading = true;
    return true;
}

const FileEntry* navigator_entry(const Navigator& nav, size_t index) {
    if (nav.model.state != FolderState::Loaded || index >= nav.model.entries.size()) return nullptr;
    return &nav.model.entries[index];
}
