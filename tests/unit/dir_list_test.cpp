// fs/dir_list: the search pattern (long paths, UNC) and listing a real temporary folder.

#include "fs/dir_list.h"

#include <algorithm>

#include "test.h"

static std::wstring pattern(const std::wstring& dir) {
    std::wstring out;
    return make_search_pattern(dir, out) ? out : L"<failed>";
}

TEST(search_pattern_appends_star) {
    CHECK_EQ(pattern(L"C:\\Windows"), L"C:\\Windows\\*");
    CHECK_EQ(pattern(L"C:\\Windows\\"), L"C:\\Windows\\*");
    CHECK_EQ(pattern(L"C:\\"), L"C:\\*");
    CHECK_EQ(pattern(L"C:/Windows/System32"), L"C:\\Windows\\System32\\*");
    CHECK_EQ(pattern(L"\\\\wsl.localhost\\Ubuntu\\usr"), L"\\\\wsl.localhost\\Ubuntu\\usr\\*");
    CHECK_EQ(pattern(L""), L"<failed>");
}

TEST(search_pattern_adds_long_path_prefix_only_when_needed) {
    const std::wstring deep = L"C:\\" + std::wstring(300, L'a');
    CHECK_EQ(pattern(deep), L"\\\\?\\" + deep + L"\\*");

    const std::wstring unc = L"\\\\server\\share\\" + std::wstring(300, L'b');
    CHECK_EQ(pattern(unc), L"\\\\?\\UNC\\server\\share\\" + std::wstring(300, L'b') + L"\\*");

    const std::wstring prefixed = L"\\\\?\\" + deep;   // already prefixed: left alone
    CHECK_EQ(pattern(prefixed), prefixed + L"\\*");
}

// Creates a fresh folder under %TEMP% and removes it (and what the test put in it) at the end.
struct TempDir {
    std::wstring path;
    TempDir() {
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        path = std::wstring(tmp) + L"ffm-tests-" + std::to_wstring(GetCurrentProcessId());
        CreateDirectoryW(path.c_str(), nullptr);
    }
    ~TempDir() {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((path + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                std::wstring p = path + L"\\" + fd.cFileName;
                if (fd.cFileName[0] == L'.') continue;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) RemoveDirectoryW(p.c_str());
                else DeleteFileW(p.c_str());
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        RemoveDirectoryW(path.c_str());
    }
    void file(const wchar_t* name, DWORD bytes) {
        HANDLE f = CreateFileW((path + L"\\" + name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        std::string data(bytes, 'x');
        DWORD written = 0;
        if (bytes) WriteFile(f, data.data(), bytes, &written, nullptr);
        CloseHandle(f);
    }
};

TEST(list_directory_returns_files_and_folders_without_dots) {
    TempDir dir;
    dir.file(L"a.txt", 10);
    dir.file(L"\u00E9t\u00E9.txt", 0);   // non-ASCII name
    CreateDirectoryW((dir.path + L"\\sub").c_str(), nullptr);

    std::vector<FileEntry> entries;
    CHECK_EQ(list_directory(dir.path, entries), (DWORD)ERROR_SUCCESS);
    CHECK_EQ(entries.size(), (size_t)3);
    std::sort(entries.begin(), entries.end(), [](const FileEntry& x, const FileEntry& y) { return x.name < y.name; });
    if (entries.size() == 3) {
        CHECK_EQ(entries[0].name, L"a.txt");
        CHECK_EQ(entries[0].size, (uint64_t)10);
        CHECK(!entry_is_dir(entries[0]));
        CHECK(entries[0].mtime != 0);
        CHECK_EQ(entries[1].name, L"sub");
        CHECK(entry_is_dir(entries[1]));
        CHECK_EQ(entries[2].name, L"\u00E9t\u00E9.txt");
    }
}

TEST(list_directory_of_an_empty_folder_succeeds) {
    TempDir dir;
    std::vector<FileEntry> entries;
    CHECK_EQ(list_directory(dir.path, entries), (DWORD)ERROR_SUCCESS);
    CHECK(entries.empty());
}

TEST(list_directory_reports_a_missing_folder) {
    std::vector<FileEntry> entries;
    DWORD err = list_directory(L"C:\\ffm-tests-this-folder-does-not-exist", entries);
    CHECK(err == ERROR_PATH_NOT_FOUND || err == ERROR_FILE_NOT_FOUND);
    CHECK(entries.empty());
}
