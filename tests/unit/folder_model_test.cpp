// model/folder_model: back/forward history and the Explorer-like sort order.

#include "model/folder_model.h"

#include "test.h"

using Paths = std::vector<std::wstring>;

TEST(history_first_navigation_records_nothing) {
    History h;
    history_commit(h, L"", L"C:\\", NavKind::New);
    CHECK(h.back.empty());
    CHECK(h.forward.empty());
}

TEST(history_new_navigation_pushes_back_and_clears_forward) {
    History h;
    h.forward = { L"C:\\old" };
    history_commit(h, L"C:\\a", L"C:\\b", NavKind::New);
    CHECK(h.back == Paths{ L"C:\\a" });
    CHECK(h.forward.empty());
}

TEST(history_new_navigation_to_the_same_folder_records_nothing) {
    History h;
    history_commit(h, L"C:\\a", L"C:\\a", NavKind::New);
    CHECK(h.back.empty());
}

TEST(history_back_then_forward_round_trip) {
    History h;
    history_commit(h, L"",      L"C:\\a", NavKind::New);
    history_commit(h, L"C:\\a", L"C:\\b", NavKind::New);
    history_commit(h, L"C:\\b", L"C:\\c", NavKind::New);
    CHECK(h.back == (Paths{ L"C:\\a", L"C:\\b" }));

    history_commit(h, L"C:\\c", L"C:\\b", NavKind::Back);
    CHECK(h.back == Paths{ L"C:\\a" });
    CHECK(h.forward == Paths{ L"C:\\c" });

    history_commit(h, L"C:\\b", L"C:\\a", NavKind::Back);
    CHECK(h.back.empty());
    CHECK(h.forward == (Paths{ L"C:\\c", L"C:\\b" }));

    history_commit(h, L"C:\\a", L"C:\\b", NavKind::Forward);
    CHECK(h.back == Paths{ L"C:\\a" });
    CHECK(h.forward == Paths{ L"C:\\c" });

    // A new navigation from the middle of the history drops what was ahead.
    history_commit(h, L"C:\\b", L"C:\\d", NavKind::New);
    CHECK(h.back == (Paths{ L"C:\\a", L"C:\\b" }));
    CHECK(h.forward.empty());
}

TEST(history_refresh_changes_nothing) {
    History h;
    h.back = { L"C:\\a" };
    h.forward = { L"C:\\c" };
    history_commit(h, L"C:\\b", L"C:\\b", NavKind::Refresh);
    CHECK(h.back == Paths{ L"C:\\a" });
    CHECK(h.forward == Paths{ L"C:\\c" });
}

static FileEntry file(const wchar_t* name) { return FileEntry{ name, 0, 0, FILE_ATTRIBUTE_ARCHIVE }; }
static FileEntry dir(const wchar_t* name) { return FileEntry{ name, 0, 0, FILE_ATTRIBUTE_DIRECTORY }; }

static Paths names(const std::vector<FileEntry>& entries) {
    Paths out;
    for (const FileEntry& e : entries) out.push_back(e.name);
    return out;
}

TEST(sort_puts_folders_first) {
    std::vector<FileEntry> e = { file(L"a.txt"), dir(L"zeta"), file(L"b.txt"), dir(L"alpha") };
    sort_entries(e);
    CHECK(names(e) == (Paths{ L"alpha", L"zeta", L"a.txt", L"b.txt" }));
}

TEST(sort_ignores_case) {
    std::vector<FileEntry> e = { file(L"cherry"), file(L"Banana"), file(L"apple") };
    sort_entries(e);
    CHECK(names(e) == (Paths{ L"apple", L"Banana", L"cherry" }));
}

TEST(sort_compares_digits_as_numbers) {
    std::vector<FileEntry> e = { file(L"file10.txt"), file(L"file2.txt"), file(L"file1.txt") };
    sort_entries(e);
    CHECK(names(e) == (Paths{ L"file1.txt", L"file2.txt", L"file10.txt" }));
}

TEST(sort_of_nothing_is_fine) {
    std::vector<FileEntry> e;
    sort_entries(e);
    CHECK(e.empty());
}
