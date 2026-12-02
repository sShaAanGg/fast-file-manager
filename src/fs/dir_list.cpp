#include "fs/dir_list.h"

static bool is_sep(wchar_t c) { return c == L'\\' || c == L'/'; }

bool make_search_pattern(const std::wstring& dir, std::wstring& pattern) {
    if (dir.empty()) return false;

    // Resolve relative paths, ".", "..", and '/' -> '\'.
    // (Paths already starting with \\?\ are passed through unchanged by Windows.)
    DWORD need = GetFullPathNameW(dir.c_str(), 0, nullptr, nullptr);
    if (need == 0) return false;
    std::wstring full(need, L'\0');
    DWORD got = GetFullPathNameW(dir.c_str(), need, &full[0], nullptr);
    if (got == 0 || got >= need) return false;
    full.resize(got);

    if (!is_sep(full.back())) full += L'\\';
    full += L'*';

    // Win32 path APIs reject paths >= MAX_PATH unless they use the \\?\ prefix,
    // which also disables normalization (that's why we normalized above).
    const bool already_prefixed = full.compare(0, 4, L"\\\\?\\") == 0;
    if (full.size() >= MAX_PATH && !already_prefixed) {
        if (full.compare(0, 2, L"\\\\") == 0)
            full = L"\\\\?\\UNC\\" + full.substr(2);   // \\server\share -> \\?\UNC\server\share
        else
            full = L"\\\\?\\" + full;                  // C:\...         -> \\?\C:\...
    }

    pattern.swap(full);
    return true;
}

static bool is_dot_or_dotdot(const wchar_t* n) {
    return n[0] == L'.' && (n[1] == 0 || (n[1] == L'.' && n[2] == 0));
}

DWORD list_directory(const std::wstring& dir, std::vector<FileEntry>& out, const ListOptions& opt) {
    std::wstring pattern;
    if (!make_search_pattern(dir, pattern)) return GetLastError() ? GetLastError() : ERROR_INVALID_NAME;

    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileExW(pattern.c_str(),
                                opt.basic_info ? FindExInfoBasic : FindExInfoStandard,
                                &fd,
                                FindExSearchNameMatch,
                                nullptr,
                                opt.large_fetch ? FIND_FIRST_EX_LARGE_FETCH : 0);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        // A drive root ("C:\") has no "." / ".." entries, so an empty one reports
        // "file not found" rather than returning nothing.
        return err == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : err;
    }

    DWORD result = ERROR_SUCCESS;
    for (;;) {
        if (!is_dot_or_dotdot(fd.cFileName)) {
            FileEntry e;
            e.name  = fd.cFileName;
            e.size  = ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
            e.mtime = ((uint64_t)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
            e.attrs = fd.dwFileAttributes;
            out.push_back(std::move(e));
        }
        if (!FindNextFileW(h, &fd)) {
            DWORD err = GetLastError();
            if (err != ERROR_NO_MORE_FILES) result = err;   // a real error mid-listing
            break;
        }
    }

    FindClose(h);   // find handles are closed with FindClose, not CloseHandle
    return result;
}
