#include "model/opening.h"

#include <algorithm>

#include "fs/path.h"

std::vector<std::wstring> selected_paths(const FolderModel& m) {
    std::vector<std::wstring> out;
    if (m.state != FolderState::Loaded) return out;
    const size_t n = std::min(m.entries.size(), m.selection.selected.size());
    out.reserve(m.selection.count);
    for (size_t i = 0; i < n; i++)
        if (m.selection.selected[i]) out.push_back(path_join(m.path, m.entries[i].name));
    return out;
}

OpenPlan plan_open_selection(const FolderModel& m) {
    OpenPlan plan;
    if (m.state != FolderState::Loaded || m.selection.count == 0) return plan;
    const size_t n = std::min(m.entries.size(), m.selection.selected.size());
    for (size_t i = 0; i < n; i++) {
        if (!m.selection.selected[i]) continue;
        const FileEntry& e = m.entries[i];
        if (!entry_is_dir(e)) {
            plan.files.push_back(path_join(m.path, e.name));
        } else if (m.selection.count == 1) {
            plan.kind = OpenPlan::Navigate;
            plan.folder = path_join(m.path, e.name);
            return plan;
        } else {
            plan.skipped_folders++;
        }
    }
    if (!plan.files.empty()) {
        plan.kind = OpenPlan::OpenFiles;
        plan.needs_confirm = plan.files.size() > kOpenConfirmAbove;
    }
    return plan;
}

bool selection_is_single_file(const FolderModel& m) {
    if (m.state != FolderState::Loaded || m.selection.count != 1) return false;
    const size_t n = std::min(m.entries.size(), m.selection.selected.size());
    for (size_t i = 0; i < n; i++)
        if (m.selection.selected[i]) return !entry_is_dir(m.entries[i]);
    return false;
}
