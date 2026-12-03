// model/opening: what Open does with the selection (decision 0007), and the right-click rule.

#include "model/opening.h"

#include "test.h"

// A loaded folder: names ending in '/' are folders.
static FolderModel folder(std::initializer_list<const wchar_t*> names) {
    FolderModel m;
    m.path = L"C:\\Work";
    m.state = FolderState::Loaded;
    for (const wchar_t* n : names) {
        std::wstring s = n;
        const bool dir = !s.empty() && s.back() == L'/';
        if (dir) s.pop_back();
        m.entries.push_back(FileEntry{ s, 0, 0, dir ? (uint32_t)FILE_ATTRIBUTE_DIRECTORY : 0u });
    }
    selection_reset(m.selection, m.entries.size());
    return m;
}

static std::wstring in_work(const wchar_t* name) { return std::wstring(L"C:\\Work\\") + name; }

TEST(open_plan_nothing_selected) {
    FolderModel m = folder({ L"a/", L"b.txt" });
    CHECK(plan_open_selection(m).kind == OpenPlan::Nothing);
    CHECK(!selection_is_single_file(m));
}

TEST(open_plan_single_folder_navigates) {
    FolderModel m = folder({ L"a/", L"b.txt" });
    selection_click(m.selection, 0);
    OpenPlan p = plan_open_selection(m);
    CHECK(p.kind == OpenPlan::Navigate);
    CHECK_EQ(p.folder, in_work(L"a"));
    CHECK(!selection_is_single_file(m));
}

TEST(open_plan_files_skip_folders) {
    FolderModel m = folder({ L"a/", L"b/", L"c.txt", L"d.txt" });
    selection_select_all(m.selection);
    OpenPlan p = plan_open_selection(m);
    CHECK(p.kind == OpenPlan::OpenFiles);
    CHECK(p.files == (std::vector<std::wstring>{ in_work(L"c.txt"), in_work(L"d.txt") }));
    CHECK_EQ(p.skipped_folders, (size_t)2);
    CHECK(!p.needs_confirm);
    CHECK(!selection_is_single_file(m));
}

TEST(open_plan_only_folders_in_a_multi_selection_opens_nothing) {
    FolderModel m = folder({ L"a/", L"b/", L"c.txt" });
    selection_click(m.selection, 0);
    selection_toggle(m.selection, 1);
    OpenPlan p = plan_open_selection(m);
    CHECK(p.kind == OpenPlan::Nothing);
    CHECK_EQ(p.skipped_folders, (size_t)2);
}

TEST(open_plan_single_file_allows_open_with) {
    FolderModel m = folder({ L"a/", L"b.txt" });
    selection_click(m.selection, 1);
    OpenPlan p = plan_open_selection(m);
    CHECK(p.kind == OpenPlan::OpenFiles);
    CHECK_EQ(p.files.size(), (size_t)1);
    CHECK(selection_is_single_file(m));
}

TEST(open_plan_confirms_above_fifteen_files) {
    std::vector<std::wstring> names;
    for (int i = 0; i < 17; i++) names.push_back(L"f" + std::to_wstring(i));
    FolderModel m;
    m.path = L"C:\\Work";
    m.state = FolderState::Loaded;
    for (const std::wstring& n : names) m.entries.push_back(FileEntry{ n, 0, 0, 0 });
    selection_reset(m.selection, m.entries.size());
    for (size_t i = 0; i < 15; i++) selection_toggle(m.selection, i);
    CHECK(!plan_open_selection(m).needs_confirm);   // exactly 15: no question
    selection_toggle(m.selection, 15);
    CHECK(plan_open_selection(m).needs_confirm);
}

TEST(open_plan_needs_a_loaded_folder) {
    FolderModel m = folder({ L"b.txt" });
    selection_click(m.selection, 0);
    m.state = FolderState::Error;
    CHECK(plan_open_selection(m).kind == OpenPlan::Nothing);
    CHECK(selected_paths(m).empty());
}

TEST(selected_paths_in_list_order) {
    FolderModel m = folder({ L"a/", L"b.txt", L"c.txt" });
    selection_click(m.selection, 2);
    selection_toggle(m.selection, 0);
    CHECK(selected_paths(m) == (std::vector<std::wstring>{ in_work(L"a"), in_work(L"c.txt") }));
}

TEST(context_click_keeps_a_selection_it_lands_in) {
    Selection s;
    selection_reset(s, 5);
    selection_click(s, 1);
    selection_toggle(s, 3);
    selection_context_click(s, 3);    // on a selected row: all of it stays, focus moves
    CHECK_EQ(s.count, (size_t)2);
    CHECK_EQ(s.focus, 3);
    selection_context_click(s, 4);    // on another row: only that one
    CHECK_EQ(s.count, (size_t)1);
    CHECK(selection_is_selected(s, 4));
    selection_context_click(s, -1);   // empty space: nothing
    CHECK_EQ(s.count, (size_t)0);
}
