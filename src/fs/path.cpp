#include "fs/path.h"

#include <windows.h>

static bool is_sep(wchar_t c) { return c == L'\\' || c == L'/'; }

// Length of the root part: "C:\" -> 3, "\\server\share" -> up to the end of the
// share name, "\\?\C:\" -> 7, "\\?\UNC\server\share" -> end of share. 0 if relative.
static size_t root_length(const std::wstring& p) {
    size_t start = 0;
    bool unc = false;
    if (p.compare(0, 8, L"\\\\?\\UNC\\") == 0) { start = 8; unc = true; }
    else if (p.compare(0, 4, L"\\\\?\\") == 0) { start = 4; }
    else if (p.size() >= 2 && is_sep(p[0]) && is_sep(p[1])) { start = 2; unc = true; }

    if (unc) {
        size_t server_end = p.find_first_of(L"\\/", start);
        if (server_end == std::wstring::npos) return p.size();
        size_t share_end = p.find_first_of(L"\\/", server_end + 1);
        return share_end == std::wstring::npos ? p.size() : share_end;
    }
    if (p.size() >= start + 2 && p[start + 1] == L':') {
        return (p.size() >= start + 3 && is_sep(p[start + 2])) ? start + 3 : start + 2;
    }
    return 0;
}

bool path_normalize(const std::wstring& in, std::wstring& out) {
    std::wstring s = in;
    // Trim whitespace and surrounding quotes (common when pasting a path).
    while (!s.empty() && iswspace(s.back())) s.pop_back();
    size_t first = 0;
    while (first < s.size() && iswspace(s[first])) first++;
    s.erase(0, first);
    if (s.size() >= 2 && s.front() == L'"' && s.back() == L'"') s = s.substr(1, s.size() - 2);
    if (s.empty()) return false;

    // "C:" alone means "current directory on C:" to Windows; users mean the drive root.
    if (s.size() == 2 && s[1] == L':') s += L'\\';

    DWORD need = GetFullPathNameW(s.c_str(), 0, nullptr, nullptr);
    if (need == 0) return false;
    std::wstring full(need, L'\0');
    DWORD got = GetFullPathNameW(s.c_str(), need, &full[0], nullptr);
    if (got == 0 || got >= need) return false;
    full.resize(got);

    // Strip trailing separators beyond the root. A drive root's '\' is part of the
    // root ("C:\"); a UNC root ends at the share name, so "\\server\share\" -> "\\server\share".
    size_t root = root_length(full);
    if (root == 0) return false;
    while (full.size() > root && is_sep(full.back())) full.pop_back();

    out.swap(full);
    return true;
}

std::wstring path_join(const std::wstring& dir, const std::wstring& name) {
    if (dir.empty()) return name;
    if (is_sep(dir.back())) return dir + name;
    return dir + L'\\' + name;
}

bool path_parent(const std::wstring& path, std::wstring& parent) {
    size_t root = root_length(path);
    if (root == 0 || path.size() <= root) return false;
    size_t sep = path.find_last_of(L"\\/");
    if (sep == std::wstring::npos) return false;
    parent = path.substr(0, sep < root ? root : sep);   // "C:\Windows" -> "C:\" (keep root's '\')
    return true;
}

std::wstring path_display_name(const std::wstring& path) {
    size_t root = root_length(path);
    if (path.size() <= root) return path;
    size_t sep = path.find_last_of(L"\\/");
    return sep == std::wstring::npos ? path : path.substr(sep + 1);
}

static bool starts_with_i(const std::wstring& s, const wchar_t* prefix) {
    size_t n = wcslen(prefix);
    return s.size() >= n && CompareStringOrdinal(s.c_str(), (int)n, prefix, (int)n, TRUE) == CSTR_EQUAL;
}

bool path_is_wsl(const std::wstring& path) {
    return starts_with_i(path, L"\\\\wsl.localhost\\") || starts_with_i(path, L"\\\\wsl$\\");
}

bool path_equal(const std::wstring& a, const std::wstring& b) {
    if (path_is_wsl(a) && path_is_wsl(b)) {
        size_t ra = root_length(a), rb = root_length(b);
        if (CompareStringOrdinal(a.c_str(), (int)ra, b.c_str(), (int)rb, TRUE) != CSTR_EQUAL) return false;
        return a.compare(ra, std::wstring::npos, b, rb, std::wstring::npos) == 0;   // Linux part: exact
    }
    return CompareStringOrdinal(a.c_str(), (int)a.size(), b.c_str(), (int)b.size(), TRUE) == CSTR_EQUAL;
}
