#include "model/folder_model.h"

#include <algorithm>

void history_commit(History& h, const std::wstring& from, const std::wstring& to, NavKind kind) {
    switch (kind) {
    case NavKind::New:
        if (!from.empty() && from != to) {
            h.back.push_back(from);
            h.forward.clear();
        }
        break;
    case NavKind::Back:
        if (!h.back.empty()) h.back.pop_back();
        if (!from.empty()) h.forward.push_back(from);
        break;
    case NavKind::Forward:
        if (!h.forward.empty()) h.forward.pop_back();
        if (!from.empty()) h.back.push_back(from);
        break;
    case NavKind::Refresh:
        break;
    }
}

static bool name_less(const FileEntry& a, const FileEntry& b) {
    int r = CompareStringEx(LOCALE_NAME_USER_DEFAULT, LINGUISTIC_IGNORECASE | SORT_DIGITSASNUMBERS,
                            a.name.c_str(), (int)a.name.size(),
                            b.name.c_str(), (int)b.name.size(),
                            nullptr, nullptr, 0);
    return r == CSTR_LESS_THAN;
}

void sort_entries(std::vector<FileEntry>& entries) {
    std::sort(entries.begin(), entries.end(), [](const FileEntry& a, const FileEntry& b) {
        bool da = entry_is_dir(a), db = entry_is_dir(b);
        if (da != db) return da;   // folders first
        return name_less(a, b);
    });
}
