// model/sidebar: pins (toggle, contains, pinned.txt text) and building the sidebar items.

#include "model/sidebar.h"

#include "test.h"

using Paths = std::vector<std::wstring>;

static const wchar_t kUbuntu[] = L"\\\\wsl.localhost\\Ubuntu";

TEST(pins_toggle_adds_then_removes) {
    PinnedFolders p;
    CHECK(pins_toggle(p, L"C:\\a"));
    CHECK(pins_toggle(p, L"C:\\b"));
    CHECK(p.paths == (Paths{ L"C:\\a", L"C:\\b" }));
    CHECK(!pins_toggle(p, L"c:\\A"));   // same folder in another case: unpins it
    CHECK(p.paths == Paths{ L"C:\\b" });
}

TEST(pins_contains_follows_the_file_system_case_rules) {
    PinnedFolders p;
    p.paths = { L"C:\\Users", L"\\\\wsl.localhost\\Ubuntu\\home\\Docs" };
    CHECK(pins_contains(p, L"c:\\users"));
    CHECK(pins_contains(p, L"\\\\wsl.localhost\\Ubuntu\\home\\Docs"));
    CHECK(!pins_contains(p, L"\\\\wsl.localhost\\Ubuntu\\home\\docs"));   // Linux: a different folder
}

TEST(pins_parse_keeps_absolute_paths_in_order) {
    PinnedFolders p;
    pins_parse(L"C:\\Windows\r\nC:\\Users\\\r\n\\\\server\\share\r\n", p);
    CHECK(p.paths == (Paths{ L"C:\\Windows", L"C:\\Users", L"\\\\server\\share" }));
}

TEST(pins_parse_skips_blank_relative_and_duplicate_lines) {
    PinnedFolders p;
    pins_parse(L"C:\\Windows\r\n\r\n   \r\nnot-absolute\r\nrelative\\dir\r\nc:\\windows\\\r\nC:\\Users", p);
    CHECK(p.paths == (Paths{ L"C:\\Windows", L"C:\\Users" }));
}

TEST(pins_parse_tolerates_bom_lf_and_trailing_spaces) {
    PinnedFolders p;
    pins_parse(L"\uFEFFC:\\Windows  \nC:\\Users\t\n", p);
    CHECK(p.paths == (Paths{ L"C:\\Windows", L"C:\\Users" }));
}

TEST(pins_parse_keeps_wsl_folders_that_differ_only_in_case) {
    PinnedFolders p;
    pins_parse(L"\\\\wsl.localhost\\Ubuntu\\home\\Docs\n\\\\wsl.localhost\\Ubuntu\\home\\docs\n", p);
    CHECK_EQ(p.paths.size(), (size_t)2);
}

TEST(pins_parse_of_empty_text_means_no_pins) {
    PinnedFolders p;
    p.paths = { L"C:\\stale" };
    pins_parse(L"", p);
    CHECK(p.paths.empty());
    pins_parse(L"\uFEFF", p);
    CHECK(p.paths.empty());
}

TEST(pins_format_round_trips_through_parse) {
    PinnedFolders p;
    p.paths = { L"C:\\Windows", L"\\\\wsl.localhost\\Ubuntu\\home\\me", L"C:\\\u00C9t\u00E9" };
    CHECK_EQ(pins_format(p), L"C:\\Windows\r\n\\\\wsl.localhost\\Ubuntu\\home\\me\r\nC:\\\u00C9t\u00E9\r\n");
    PinnedFolders back;
    pins_parse(pins_format(p), back);
    CHECK(back.paths == p.paths);
    CHECK_EQ(pins_format(PinnedFolders{}), L"");
}

static SidebarDistro distro(const wchar_t* name, const wchar_t* home) {
    SidebarDistro d;
    d.name = name;
    d.default_uid = 1000;
    d.root = std::wstring(L"\\\\wsl.localhost\\") + name;
    d.home = home;
    return d;
}

TEST(sidebar_build_lists_pins_then_wsl) {
    PinnedFolders pins;
    pins.paths = { L"C:\\Users\\me\\Desktop", L"C:\\" };
    std::vector<SidebarDistro> distros = { distro(L"Ubuntu", L"") };
    SidebarModel m;
    sidebar_build(m, pins, distros, L"");

    CHECK_EQ(m.items.size(), (size_t)6);
    if (m.items.size() != 6) return;
    CHECK(m.items[0].kind == SidebarItemKind::Heading);
    CHECK_EQ(m.items[0].label, L"Pinned");
    CHECK(m.items[1].kind == SidebarItemKind::Pinned);
    CHECK_EQ(m.items[1].label, L"Desktop");
    CHECK_EQ(m.items[1].path, L"C:\\Users\\me\\Desktop");
    CHECK_EQ(m.items[2].label, L"C:\\");
    CHECK_EQ(m.items[2].index, (size_t)1);
    CHECK(m.items[3].kind == SidebarItemKind::Heading);
    CHECK_EQ(m.items[3].label, L"WSL");
    CHECK(m.items[4].kind == SidebarItemKind::WslRoot);
    CHECK_EQ(m.items[4].label, L"Ubuntu");
    CHECK_EQ(m.items[4].path, kUbuntu);
    CHECK(m.items[5].kind == SidebarItemKind::WslHome);
    CHECK_EQ(m.items[5].label, L"Home");
    CHECK_EQ(m.items[5].path, L"");       // not resolved yet
    CHECK_EQ(m.items[5].indent, 1);
    CHECK_EQ(m.current, -1);
}

TEST(sidebar_build_without_distros_has_no_wsl_heading) {
    PinnedFolders pins;
    pins.paths = { L"C:\\" };
    SidebarModel m;
    sidebar_build(m, pins, {}, L"");
    CHECK_EQ(m.items.size(), (size_t)2);
}

TEST(sidebar_build_with_no_pins_keeps_the_heading) {
    SidebarModel m;
    sidebar_build(m, PinnedFolders{}, { distro(L"Debian", L"") }, L"");
    CHECK_EQ(m.items.size(), (size_t)4);   // Pinned, WSL, Debian, Home
    if (m.items.size() == 4) CHECK_EQ(m.items[2].index, (size_t)0);
}

TEST(sidebar_current_follows_the_folder_shown) {
    PinnedFolders pins;
    pins.paths = { L"C:\\Windows" };
    std::vector<SidebarDistro> distros = { distro(L"Ubuntu", L"\\\\wsl.localhost\\Ubuntu\\home\\me") };
    SidebarModel m;
    sidebar_build(m, pins, distros, L"c:\\windows");
    CHECK_EQ(m.current, 1);

    sidebar_set_current(m, L"\\\\wsl.localhost\\Ubuntu\\home\\me");
    CHECK_EQ(m.current, 4);   // Pinned, C:\Windows, WSL, Ubuntu, Home
    sidebar_set_current(m, L"\\\\wsl.localhost\\Ubuntu\\home\\ME");   // Linux case matters
    CHECK_EQ(m.current, -1);
    sidebar_set_current(m, L"C:\\Elsewhere");
    CHECK_EQ(m.current, -1);
    sidebar_set_current(m, L"");   // nothing loaded: never matches the unresolved, empty paths
    CHECK_EQ(m.current, -1);
}

// Heading, A, B, Heading, C, D (indexes 0..5).
static SidebarModel stepping_model() {
    SidebarModel m;
    m.items.push_back({ SidebarItemKind::Heading, L"Pinned", L"", 0, 0 });
    m.items.push_back({ SidebarItemKind::Pinned, L"A", L"C:\\A", 0, 0 });
    m.items.push_back({ SidebarItemKind::Pinned, L"B", L"C:\\B", 1, 0 });
    m.items.push_back({ SidebarItemKind::Heading, L"WSL", L"", 0, 0 });
    m.items.push_back({ SidebarItemKind::WslRoot, L"C", L"\\\\wsl.localhost\\C", 0, 0 });
    m.items.push_back({ SidebarItemKind::WslHome, L"D", L"", 0, 1 });
    return m;
}

TEST(sidebar_step_skips_headings_and_clamps) {
    const SidebarModel m = stepping_model();
    CHECK_EQ(sidebar_step(m, 1, 1), 2);
    CHECK_EQ(sidebar_step(m, 2, 1), 4);     // over the WSL heading
    CHECK_EQ(sidebar_step(m, 4, -1), 2);
    CHECK_EQ(sidebar_step(m, 1, -1), 1);    // stays on the first item, not the heading
    CHECK_EQ(sidebar_step(m, 5, 1), 5);
    CHECK_EQ(sidebar_step(m, 2, 1000), 5);  // End
    CHECK_EQ(sidebar_step(m, 4, -1000), 1); // Home
}

TEST(sidebar_step_from_nowhere_or_a_heading) {
    const SidebarModel m = stepping_model();
    CHECK_EQ(sidebar_step(m, -1, 1), 1);
    CHECK_EQ(sidebar_step(m, 99, 0), 1);
    CHECK_EQ(sidebar_step(m, 3, 0), 4);     // a heading: the next item
    CHECK_EQ(sidebar_step(m, 2, 0), 2);

    SidebarModel trailing = m;              // a heading with nothing after it
    trailing.items.push_back({ SidebarItemKind::Heading, L"Empty", L"", 0, 0 });
    CHECK_EQ(sidebar_step(trailing, 6, 0), 5);

    SidebarModel only_headings;
    only_headings.items.push_back({ SidebarItemKind::Heading, L"Pinned", L"", 0, 0 });
    CHECK_EQ(sidebar_step(only_headings, 0, 1), -1);
    CHECK_EQ(sidebar_step(SidebarModel(), -1, 1), -1);
}
