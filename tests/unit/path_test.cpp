// fs/path: normalizing, parents, display names, WSL detection and comparison.

#include "fs/path.h"

#include "test.h"

static std::wstring norm(const wchar_t* in) {
    std::wstring out;
    return path_normalize(in, out) ? out : L"<failed>";
}

static std::wstring parent(const wchar_t* in) {
    std::wstring out;
    return path_parent(in, out) ? out : L"<none>";
}

TEST(path_normalize_cleans_up_drive_paths) {
    CHECK_EQ(norm(L"C:\\Windows\\"), L"C:\\Windows");
    CHECK_EQ(norm(L"C:\\Windows\\\\"), L"C:\\Windows");
    CHECK_EQ(norm(L"c:/windows/system32"), L"c:\\windows\\system32");   // case is kept
    CHECK_EQ(norm(L"C:\\Windows\\..\\Users\\.\\Public"), L"C:\\Users\\Public");
}

TEST(path_normalize_trims_whitespace_and_quotes) {
    CHECK_EQ(norm(L"  C:\\Windows  "), L"C:\\Windows");
    CHECK_EQ(norm(L"\"C:\\Program Files\""), L"C:\\Program Files");
}

TEST(path_normalize_bare_drive_means_its_root) {
    CHECK_EQ(norm(L"C:"), L"C:\\");
    CHECK_EQ(norm(L"C:\\"), L"C:\\");
}

TEST(path_normalize_unc_and_wsl) {
    CHECK_EQ(norm(L"\\\\server\\share\\"), L"\\\\server\\share");
    CHECK_EQ(norm(L"\\\\server\\share\\dir\\"), L"\\\\server\\share\\dir");
    CHECK_EQ(norm(L"\\\\wsl.localhost\\Ubuntu\\home\\"), L"\\\\wsl.localhost\\Ubuntu\\home");
    CHECK_EQ(norm(L"//wsl.localhost/Ubuntu/usr/bin"), L"\\\\wsl.localhost\\Ubuntu\\usr\\bin");
}

TEST(path_normalize_rejects_empty) {
    std::wstring out;
    CHECK(!path_normalize(L"", out));
    CHECK(!path_normalize(L"   ", out));
    CHECK(!path_normalize(L"\"\"", out));
}

TEST(path_parent_walks_up_to_the_root) {
    CHECK_EQ(parent(L"C:\\a\\b"), L"C:\\a");
    CHECK_EQ(parent(L"C:\\Windows"), L"C:\\");   // keeps the root's backslash
    CHECK_EQ(parent(L"C:\\"), L"<none>");
    CHECK_EQ(parent(L"\\\\server\\share\\dir"), L"\\\\server\\share");
    CHECK_EQ(parent(L"\\\\server\\share"), L"<none>");
    CHECK_EQ(parent(L"\\\\wsl.localhost\\Ubuntu\\home"), L"\\\\wsl.localhost\\Ubuntu");
    CHECK_EQ(parent(L"\\\\wsl.localhost\\Ubuntu"), L"<none>");
    CHECK_EQ(parent(L"\\\\?\\C:\\a"), L"\\\\?\\C:\\");
    CHECK_EQ(parent(L"relative\\path"), L"<none>");
}

TEST(path_display_name_is_the_last_component_or_the_root) {
    CHECK_EQ(path_display_name(L"C:\\Windows\\System32"), L"System32");
    CHECK_EQ(path_display_name(L"C:\\"), L"C:\\");
    CHECK_EQ(path_display_name(L"\\\\wsl.localhost\\Ubuntu"), L"\\\\wsl.localhost\\Ubuntu");
    CHECK_EQ(path_display_name(L"\\\\wsl.localhost\\Ubuntu\\home"), L"home");
}

TEST(path_join_adds_one_separator) {
    CHECK_EQ(path_join(L"C:\\", L"Windows"), L"C:\\Windows");
    CHECK_EQ(path_join(L"C:\\Windows", L"System32"), L"C:\\Windows\\System32");
    CHECK_EQ(path_join(L"", L"name"), L"name");
}

TEST(path_is_wsl_recognizes_both_prefixes) {
    CHECK(path_is_wsl(L"\\\\wsl.localhost\\Ubuntu\\home"));
    CHECK(path_is_wsl(L"\\\\WSL.LOCALHOST\\Ubuntu"));
    CHECK(path_is_wsl(L"\\\\wsl$\\Ubuntu\\etc"));
    CHECK(!path_is_wsl(L"\\\\wsl.localhostx\\Ubuntu"));
    CHECK(!path_is_wsl(L"\\\\server\\share"));
    CHECK(!path_is_wsl(L"C:\\wsl.localhost"));
}

TEST(path_equal_ignores_case_on_windows_paths) {
    CHECK(path_equal(L"C:\\Windows", L"c:\\WINDOWS"));
    CHECK(path_equal(L"\\\\Server\\Share\\Dir", L"\\\\server\\share\\dir"));
    CHECK(!path_equal(L"C:\\Windows", L"C:\\Windows\\System32"));
}

TEST(path_equal_is_case_sensitive_inside_wsl) {
    // Linux names differ by case: /home/Docs and /home/docs are different folders.
    CHECK(!path_equal(L"\\\\wsl.localhost\\Ubuntu\\home\\Docs", L"\\\\wsl.localhost\\Ubuntu\\home\\docs"));
    CHECK(path_equal(L"\\\\wsl.localhost\\Ubuntu\\home\\docs", L"\\\\wsl.localhost\\Ubuntu\\home\\docs"));
    // ...but the "\\wsl.localhost\<distro>" root is a Windows name, compared without case.
    CHECK(path_equal(L"\\\\WSL.localhost\\ubuntu\\home", L"\\\\wsl.localhost\\Ubuntu\\home"));
    CHECK(!path_equal(L"\\\\wsl$\\Ubuntu\\home", L"\\\\wsl.localhost\\Ubuntu\\home"));
}
