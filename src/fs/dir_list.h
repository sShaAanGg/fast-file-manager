#pragma once
// Directory enumeration: the hot path of the whole file manager.
//
// Uses FindFirstFileExW/FindNextFileW directly (no Shell/COM), which returns
// name + size + timestamps + attributes in one pass: no per-file stat() calls.

#include <windows.h>
#include <stdint.h>

#include <string>
#include <vector>

struct FileEntry {
    std::wstring name;
    uint64_t size;        // bytes (0 for directories)
    uint64_t mtime;       // last write time, FILETIME ticks (100 ns since 1601-01-01 UTC)
    uint32_t attrs;       // FILE_ATTRIBUTE_* bit flags
};

static inline bool entry_is_dir(const FileEntry& e) {
    return (e.attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

struct ListOptions {
    bool basic_info  = true;  // FindExInfoBasic: skip generating 8.3 short names
    bool large_fetch = true;  // FIND_FIRST_EX_LARGE_FETCH: bigger kernel buffer per call
};

// Lists the entries of `dir` (excluding "." and "..") and appends them to `out`.
// `dir` may be relative, use '/' or '\', have a trailing separator, be a UNC path
// (including \\wsl.localhost\<distro>\...), or exceed MAX_PATH.
// Returns ERROR_SUCCESS (0) or a Win32 error code; an empty directory is success.
DWORD list_directory(const std::wstring& dir, std::vector<FileEntry>& out,
                     const ListOptions& opt = ListOptions());

// Converts `dir` into the "<abs path>\*" pattern FindFirstFileExW expects,
// adding the \\?\ (or \\?\UNC\) prefix only when the path is too long for MAX_PATH.
// Exposed for testing.
bool make_search_pattern(const std::wstring& dir, std::wstring& pattern);
