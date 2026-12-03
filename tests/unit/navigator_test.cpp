// model/navigator: load requests, stale results, history, errors, the loading indicator.

#include "model/navigator.h"

#include "test.h"

using Paths = std::vector<std::wstring>;

// A successful result for `req`, with `n` files.
static FolderLoad loaded(const LoadRequest& req, size_t n = 2, const wchar_t* path = nullptr) {
    FolderLoad r;
    r.generation = req.generation;
    r.path = path ? path : req.path;
    r.wsl_home_distro = req.wsl_distro;
    for (size_t i = 0; i < n; i++) r.entries.push_back(FileEntry{ L"f" + std::to_wstring(i), 0, 0, 0 });
    return r;
}

static FolderLoad failed(const LoadRequest& req, DWORD error = ERROR_PATH_NOT_FOUND) {
    FolderLoad r;
    r.generation = req.generation;
    r.path = req.path;
    r.wsl_home_distro = req.wsl_distro;
    r.error = error;
    return r;
}

// Navigates to `path` and applies a successful result.
static void visit(Navigator& nav, const wchar_t* path) {
    LoadRequest req;
    if (!navigator_go(nav, path, NavKind::New, req)) return;
    FolderLoad r = loaded(req);
    navigator_apply(nav, r);
}

TEST(navigator_go_normalizes_and_counts_generations) {
    Navigator nav;
    LoadRequest req;
    CHECK(navigator_go(nav, L"c:/windows/", NavKind::New, req));
    CHECK_EQ(req.path, L"c:\\windows");
    CHECK_EQ(req.generation, (uint64_t)1);
    CHECK(req.wsl_distro.empty());
    CHECK(nav.model.loading);
    CHECK(nav.model.state == FolderState::Empty);   // nothing shown until the result arrives

    CHECK(navigator_go(nav, L"C:\\Users", NavKind::New, req));
    CHECK_EQ(req.generation, (uint64_t)2);
}

TEST(navigator_go_rejects_an_invalid_path_without_changing_anything) {
    Navigator nav;
    LoadRequest req;
    req.path = L"untouched";
    CHECK(!navigator_go(nav, L"   ", NavKind::New, req));
    CHECK_EQ(nav.generation, (uint64_t)0);
    CHECK(!nav.model.loading);
    CHECK_EQ(req.path, L"untouched");
}

TEST(navigator_apply_shows_the_loaded_folder) {
    Navigator nav;
    LoadRequest req;
    navigator_go(nav, L"C:\\Windows", NavKind::New, req);
    FolderLoad r = loaded(req, 3);
    NavOutcome o = navigator_apply(nav, r);
    CHECK(o.kind == NavOutcome::Loaded);
    CHECK(o.list_changed);
    CHECK(o.new_folder);
    CHECK(!o.kept_folder);
    CHECK(o.resolved_wsl_home_distro.empty());
    CHECK_EQ(nav.model.path, L"C:\\Windows");
    CHECK_EQ(nav.model.entries.size(), (size_t)3);
    CHECK(nav.model.state == FolderState::Loaded);
    CHECK(!nav.model.loading);
    CHECK(nav.history.back.empty());   // the first folder has nothing to go back to
}

TEST(navigator_apply_ignores_results_of_older_navigations) {
    Navigator nav;
    LoadRequest slow, fast;
    navigator_go(nav, L"\\\\server\\slow", NavKind::New, slow);
    navigator_go(nav, L"C:\\Windows", NavKind::New, fast);   // the user moved on

    FolderLoad late = loaded(slow);
    NavOutcome o = navigator_apply(nav, late);
    CHECK(o.kind == NavOutcome::Stale);
    CHECK(!o.list_changed);
    CHECK(nav.model.state == FolderState::Empty);
    CHECK(nav.model.loading);                     // still waiting for the newer one
    CHECK_EQ(late.entries.size(), (size_t)2);     // a stale result's entries aren't taken

    FolderLoad current = loaded(fast);
    CHECK(navigator_apply(nav, current).kind == NavOutcome::Loaded);
    CHECK_EQ(nav.model.path, L"C:\\Windows");
}

TEST(navigator_back_forward_up_build_requests_from_the_history) {
    Navigator nav;
    LoadRequest req;
    CHECK(!navigator_back(nav, req));
    CHECK(!navigator_forward(nav, req));
    CHECK(!navigator_up(nav, req));
    CHECK(!navigator_refresh(nav, req));

    visit(nav, L"C:\\Windows");
    visit(nav, L"C:\\Windows\\System32");
    CHECK(nav.history.back == Paths{ L"C:\\Windows" });

    CHECK(navigator_back(nav, req));
    CHECK_EQ(req.path, L"C:\\Windows");
    CHECK(nav.history.back == Paths{ L"C:\\Windows" });   // unchanged until the result arrives
    FolderLoad r = loaded(req);
    navigator_apply(nav, r);
    CHECK(nav.history.back.empty());
    CHECK(nav.history.forward == Paths{ L"C:\\Windows\\System32" });

    CHECK(navigator_forward(nav, req));
    CHECK_EQ(req.path, L"C:\\Windows\\System32");

    CHECK(navigator_up(nav, req));   // from C:\Windows (the forward request wasn't applied)
    CHECK_EQ(req.path, L"C:\\");
}

TEST(navigator_up_stops_at_a_root) {
    Navigator nav;
    visit(nav, L"C:\\");
    LoadRequest req;
    CHECK(!navigator_up(nav, req));
}

TEST(navigator_refresh_keeps_the_scroll_position) {
    Navigator nav;
    visit(nav, L"C:\\Windows");
    LoadRequest req;
    CHECK(navigator_refresh(nav, req));
    CHECK_EQ(req.path, L"C:\\Windows");
    FolderLoad r = loaded(req, 5);
    NavOutcome o = navigator_apply(nav, r);
    CHECK(o.kind == NavOutcome::Loaded);
    CHECK(o.list_changed);
    CHECK(!o.new_folder);                 // same folder: don't jump back to the top
    CHECK(nav.history.back.empty());      // a refresh isn't a step in the history
    CHECK_EQ(nav.model.entries.size(), (size_t)5);
}

TEST(navigator_failed_first_load_shows_the_error) {
    Navigator nav;
    LoadRequest req;
    navigator_go(nav, L"C:\\missing", NavKind::New, req);
    FolderLoad r = failed(req, ERROR_PATH_NOT_FOUND);
    NavOutcome o = navigator_apply(nav, r);
    CHECK(o.kind == NavOutcome::Failed);
    CHECK(!o.kept_folder);
    CHECK(o.list_changed);
    CHECK(nav.model.state == FolderState::Error);
    CHECK_EQ(nav.model.error, (DWORD)ERROR_PATH_NOT_FOUND);
    CHECK_EQ(nav.model.error_path, L"C:\\missing");
    CHECK(nav.model.path.empty());
}

TEST(navigator_failure_keeps_the_current_folder) {
    Navigator nav;
    visit(nav, L"C:\\Windows");
    LoadRequest req;
    navigator_go(nav, L"C:\\missing", NavKind::New, req);
    FolderLoad r = failed(req);
    NavOutcome o = navigator_apply(nav, r);
    CHECK(o.kind == NavOutcome::Failed);
    CHECK(o.kept_folder);
    CHECK(!o.list_changed);   // "Loading…" was never shown, so the list is still right
    CHECK(nav.model.state == FolderState::Loaded);
    CHECK_EQ(nav.model.path, L"C:\\Windows");
    CHECK_EQ(nav.model.entries.size(), (size_t)2);
    CHECK(nav.history.back.empty());
    CHECK(!nav.model.loading);
}

TEST(navigator_loading_indicator_only_while_a_navigation_is_in_flight) {
    Navigator nav;
    CHECK(!navigator_loading_timeout(nav));   // nothing in flight
    visit(nav, L"C:\\Windows");
    CHECK(!navigator_loading_timeout(nav));   // already arrived

    LoadRequest req;
    navigator_go(nav, L"C:\\missing", NavKind::New, req);
    CHECK(navigator_loading_timeout(nav));
    CHECK(nav.model.show_loading);

    FolderLoad r = failed(req);
    NavOutcome o = navigator_apply(nav, r);
    CHECK(o.kept_folder);
    CHECK(o.list_changed);   // "Loading…" must be replaced by the folder again
    CHECK(!o.new_folder);
    CHECK(!nav.model.show_loading);
}

TEST(navigator_wsl_home_request_and_result) {
    Navigator nav;
    LoadRequest req;
    navigator_go_wsl_home(nav, L"\\\\wsl.localhost\\Ubuntu", L"Ubuntu", 1000, req);
    CHECK_EQ(req.path, L"\\\\wsl.localhost\\Ubuntu");
    CHECK_EQ(req.wsl_distro, L"Ubuntu");
    CHECK_EQ(req.wsl_uid, (uint32_t)1000);
    CHECK_EQ(req.generation, (uint64_t)1);

    FolderLoad r = loaded(req, 1, L"\\\\wsl.localhost\\Ubuntu\\home\\me");
    NavOutcome o = navigator_apply(nav, r);
    CHECK(o.kind == NavOutcome::Loaded);
    CHECK_EQ(o.resolved_wsl_home_distro, L"Ubuntu");
    CHECK_EQ(nav.model.path, L"\\\\wsl.localhost\\Ubuntu\\home\\me");
}

// A successful result for `req` listing `names` (all folders).
static FolderLoad listing(const LoadRequest& req, std::initializer_list<const wchar_t*> names) {
    FolderLoad r = loaded(req, 0);
    for (const wchar_t* n : names) r.entries.push_back(FileEntry{ n, 0, 0, FILE_ATTRIBUTE_DIRECTORY });
    return r;
}

static void visit_listing(Navigator& nav, const wchar_t* path, std::initializer_list<const wchar_t*> names,
                          NavKind kind = NavKind::New) {
    LoadRequest req;
    if (!navigator_go(nav, path, kind, req)) return;
    FolderLoad r = listing(req, names);
    navigator_apply(nav, r);
}

TEST(navigator_new_folder_starts_with_nothing_selected) {
    Navigator nav;
    visit_listing(nav, L"C:\\Windows", { L"a", L"b" });
    CHECK_EQ(nav.model.selection.count, (size_t)0);
    CHECK_EQ(nav.model.selection.focus, -1);
    CHECK_EQ(nav.model.selection.selected.size(), (size_t)2);
}

TEST(navigator_up_selects_the_folder_you_came_from) {
    Navigator nav;
    visit_listing(nav, L"c:\\windows\\system32", { L"drivers" });   // typed in lower case
    LoadRequest req;
    CHECK(navigator_up(nav, req));
    FolderLoad r = listing(req, { L"addins", L"System32", L"Temp" });
    navigator_apply(nav, r);
    CHECK_EQ(nav.model.selection.count, (size_t)1);
    CHECK(selection_is_selected(nav.model.selection, 1));
    CHECK_EQ(nav.model.selection.focus, 1);
}

TEST(navigator_back_to_the_parent_selects_the_folder_you_came_from) {
    Navigator nav;
    visit_listing(nav, L"C:\\Users", { L"Public", L"me" });
    visit_listing(nav, L"C:\\Users\\me", { L"Desktop" });
    LoadRequest req;
    CHECK(navigator_back(nav, req));
    FolderLoad r = listing(req, { L"Public", L"me" });
    navigator_apply(nav, r);
    CHECK_EQ(nav.model.selection.focus, 1);
    CHECK_EQ(nav.model.selection.count, (size_t)1);
}

TEST(navigator_back_to_an_unrelated_folder_selects_nothing) {
    Navigator nav;
    visit_listing(nav, L"C:\\Users", { L"me" });
    visit_listing(nav, L"D:\\Work", { L"x" });
    LoadRequest req;
    CHECK(navigator_back(nav, req));
    FolderLoad r = listing(req, { L"me" });
    navigator_apply(nav, r);
    CHECK_EQ(nav.model.selection.count, (size_t)0);
}

TEST(navigator_up_in_wsl_matches_the_exact_case) {
    Navigator nav;
    visit_listing(nav, L"\\\\wsl.localhost\\Ubuntu\\home\\Docs", { L"x" });
    LoadRequest req;
    CHECK(navigator_up(nav, req));
    FolderLoad r = listing(req, { L"docs", L"Docs" });   // two folders in Linux
    navigator_apply(nav, r);
    CHECK_EQ(nav.model.selection.focus, 1);
    CHECK(!selection_is_selected(nav.model.selection, 0));
}

TEST(navigator_refresh_keeps_the_selection_by_name) {
    Navigator nav;
    visit_listing(nav, L"C:\\Work", { L"a", L"b", L"c" });
    selection_click_with_keys(nav.model.selection, 1, false, false);
    selection_click_with_keys(nav.model.selection, 2, true, false);

    LoadRequest req;
    CHECK(navigator_refresh(nav, req));
    FolderLoad r = listing(req, { L"a", L"aa", L"b", L"c" });   // "aa" appeared meanwhile
    navigator_apply(nav, r);
    CHECK_EQ(nav.model.selection.count, (size_t)2);
    CHECK(selection_is_selected(nav.model.selection, 2));
    CHECK(selection_is_selected(nav.model.selection, 3));
    CHECK_EQ(nav.model.selection.focus, 3);
}

TEST(navigator_failure_keeps_the_selection) {
    Navigator nav;
    visit_listing(nav, L"C:\\Work", { L"a", L"b" });
    selection_click_with_keys(nav.model.selection, 1, false, false);
    LoadRequest req;
    navigator_go(nav, L"C:\\missing", NavKind::New, req);
    FolderLoad r = failed(req);
    navigator_apply(nav, r);
    CHECK_EQ(nav.model.selection.count, (size_t)1);
    CHECK_EQ(nav.model.selection.focus, 1);
}

TEST(navigator_entry_only_for_a_loaded_folder) {
    Navigator nav;
    CHECK(navigator_entry(nav, 0) == nullptr);
    visit(nav, L"C:\\Windows");
    const FileEntry* e = navigator_entry(nav, 1);
    CHECK(e != nullptr);
    if (e) CHECK_EQ(e->name, L"f1");
    CHECK(navigator_entry(nav, 2) == nullptr);
}
