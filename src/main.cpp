// Milestone 1: list one directory as fast as possible, print count + elapsed time.
//
// Usage: ffm.exe <directory>
//   e.g. ffm.exe C:\Windows\System32
//        ffm.exe \\wsl.localhost\Ubuntu\usr\bin

#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <stdio.h>

#include <string>
#include <vector>

struct FileEntry {
    std::wstring name;
    // TODO(you): what else is worth keeping from WIN32_FIND_DATAW?
    //            (size? last-write time? attributes?) Pick the types carefully.
};

int wmain(int argc, wchar_t** argv) {
    // Make wprintf output UTF-16 correctly to the console (so 報告.txt prints right).
    _setmode(_fileno(stdout), _O_U16TEXT);

    if (argc < 2) {
        fwprintf(stderr, L"usage: %ls <directory>\n", argv[0]);
        return 1;
    }

    const wchar_t* dir = argv[1];
    std::vector<FileEntry> entries;

    // TODO(you) 1: start a timer with QueryPerformanceFrequency / QueryPerformanceCounter.

    // TODO(you) 2: build the search pattern from `dir`.
    //              What must be appended? What if the user already typed a trailing '\'?

    // TODO(you) 3: call FindFirstFileExW. Check its docs for:
    //              - the info level  (FindExInfoStandard vs FindExInfoBasic)
    //              - the flags        (0 vs FIND_FIRST_EX_LARGE_FETCH)
    //              Handle failure: what does it return, and how do you get the error code?

    // TODO(you) 4: loop with FindNextFileW, skipping "." and "..", pushing into `entries`.
    //              How do you tell "no more files" apart from a real error?

    // TODO(you) 5: close the handle (which function? not CloseHandle!).

    // TODO(you) 6: stop the timer, print entries.size() and elapsed milliseconds.

    (void)dir;
    return 0;
}
