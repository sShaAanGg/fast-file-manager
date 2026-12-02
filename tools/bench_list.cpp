// ffm-bench: directory listing benchmark CLI (Milestone 1).
//
// Usage: ffm-bench.exe <directory> [options]
//   --standard        use FindExInfoStandard instead of FindExInfoBasic
//   --no-large-fetch  don't pass FIND_FIRST_EX_LARGE_FETCH
//   --repeat N        list N times and report each run (first run is usually "cold")
//   --print           print every entry
//
// Examples:
//   ffm-bench.exe C:\Windows\System32 --repeat 5
//   ffm-bench.exe \\wsl.localhost\Ubuntu\usr\bin --standard --no-large-fetch

#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <wchar.h>

#include <algorithm>
#include <string>
#include <vector>

#include "core/timer.h"
#include "fs/dir_list.h"

// Console: UTF-16 (WriteConsoleW, prints any script correctly).
// Pipe/file: UTF-8 (UTF-16 bytes in a pipe show up as "p a t t e r n").
static void setup_text_stream(FILE* f) {
    DWORD mode;
    HANDLE h = (HANDLE)_get_osfhandle(_fileno(f));
    _setmode(_fileno(f), GetConsoleMode(h, &mode) ? _O_U16TEXT : _O_U8TEXT);
}

static void print_error(const wchar_t* what, DWORD err) {
    fflush(stdout);   // keep ordering sane when stdout is a buffered pipe
    wchar_t* msg = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, err, 0, (wchar_t*)&msg, 0, nullptr);
    if (msg) {   // system messages end in "\r\n"; trim it
        size_t n = wcslen(msg);
        while (n && (msg[n - 1] == L'\r' || msg[n - 1] == L'\n' || msg[n - 1] == L' ')) msg[--n] = 0;
    }
    fwprintf(stderr, L"error: %ls: %ls (%lu)\n", what, msg ? msg : L"unknown error", err);
    if (msg) LocalFree(msg);
}

static void print_entry(const FileEntry& e) {
    FILETIME ft, local;
    SYSTEMTIME st;
    ft.dwLowDateTime  = (DWORD)e.mtime;
    ft.dwHighDateTime = (DWORD)(e.mtime >> 32);
    FileTimeToLocalFileTime(&ft, &local);
    FileTimeToSystemTime(&local, &st);

    if (entry_is_dir(e))
        wprintf(L"%04u-%02u-%02u %02u:%02u  %15ls  %ls\\\n",
                st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, L"<DIR>", e.name.c_str());
    else
        wprintf(L"%04u-%02u-%02u %02u:%02u  %15llu  %ls\n",
                st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute,
                (unsigned long long)e.size, e.name.c_str());
}

int wmain(int argc, wchar_t** argv) {
    setup_text_stream(stdout);
    setup_text_stream(stderr);

    const wchar_t* dir = nullptr;
    ListOptions opt;
    int repeat = 1;
    bool print = false;

    for (int i = 1; i < argc; i++) {
        if      (!wcscmp(argv[i], L"--standard"))        opt.basic_info = false;
        else if (!wcscmp(argv[i], L"--no-large-fetch"))  opt.large_fetch = false;
        else if (!wcscmp(argv[i], L"--print"))           print = true;
        else if (!wcscmp(argv[i], L"--repeat") && i + 1 < argc) repeat = std::max(1, _wtoi(argv[++i]));
        else if (argv[i][0] == L'-' && argv[i][1] == L'-') { fwprintf(stderr, L"unknown option: %ls\n", argv[i]); return 1; }
        else dir = argv[i];
    }
    if (!dir) {
        fwprintf(stderr, L"usage: %ls <directory> [--standard] [--no-large-fetch] [--repeat N] [--print]\n", argv[0]);
        return 1;
    }

    std::wstring pattern;
    if (make_search_pattern(dir, pattern)) wprintf(L"pattern : %ls\n", pattern.c_str());
    wprintf(L"options : %ls, %ls\n",
            opt.basic_info ? L"FindExInfoBasic" : L"FindExInfoStandard",
            opt.large_fetch ? L"LARGE_FETCH" : L"no LARGE_FETCH");

    std::vector<FileEntry> entries;
    std::vector<double> times;
    for (int r = 0; r < repeat; r++) {
        entries.clear();
        int64_t t0 = timer_now();
        DWORD err = list_directory(dir, entries, opt);
        double ms = timer_ms_since(t0);
        if (err != ERROR_SUCCESS) { print_error(dir, err); return 2; }
        times.push_back(ms);
        wprintf(L"run %-3d : %9.3f ms\n", r + 1, ms);
    }

    size_t dirs = 0;
    uint64_t bytes = 0;
    for (const FileEntry& e : entries) {
        if (entry_is_dir(e)) dirs++;
        else bytes += e.size;
    }

    if (print) {
        std::sort(entries.begin(), entries.end(), [](const FileEntry& a, const FileEntry& b) {
            if (entry_is_dir(a) != entry_is_dir(b)) return entry_is_dir(a);   // folders first
            return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
        });
        for (const FileEntry& e : entries) print_entry(e);
    }

    std::sort(times.begin(), times.end());
    wprintf(L"entries : %zu (%zu dirs, %zu files, %llu bytes)\n",
            entries.size(), dirs, entries.size() - dirs, (unsigned long long)bytes);
    if (repeat > 1)
        wprintf(L"time    : min %.3f ms, median %.3f ms, max %.3f ms\n",
                times.front(), times[times.size() / 2], times.back());
    return 0;
}
