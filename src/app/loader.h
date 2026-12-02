#pragma once
// Folder loader: one dedicated worker thread (decision 0002).
//
//   UI thread                         loader thread
//   loader_request(path, gen) ──────► list_directory + sort_entries
//                                     PostMessage(notify, WM_APP_LOAD_RESULT, 0, LoadResult*)
//   WM_APP_LOAD_RESULT ◄───────────── (result ownership passes to the UI thread)
//
// "Latest wins": the request slot holds only the newest request; older ones that
// were never started are dropped. A request arriving while the worker is busy with
// an older one also cancels that one's blocking I/O (CancelSynchronousIo), so a
// stuck network/WSL path doesn't hold up the next navigation.

#include <windows.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "fs/dir_list.h"

// Posted to the notify window. lParam = LoadResult*; the receiver owns it and must delete it.
constexpr UINT WM_APP_LOAD_RESULT = WM_APP + 1;

struct LoadResult {
    uint64_t generation = 0;
    std::wstring path;                // for a WSL-home request: the resolved home (or the root, on failure)
    std::wstring wsl_home_distro;     // set for a WSL-home request (decision 0006)
    std::vector<FileEntry> entries;   // sorted (sort_entries)
    DWORD error = ERROR_SUCCESS;
    bool is_final = true;             // always true for now; reserved for chunked delivery (0002)
    double list_ms = 0;
    double sort_ms = 0;
};

struct Loader;

// Starts the worker thread. Results are posted to `notify`. Returns null on failure.
Loader* loader_start(HWND notify);

// Asks for `path` to be listed. `generation` must increase with every call.
void loader_request(Loader* loader, const std::wstring& path, uint64_t generation);

// Asks for a WSL distro's home folder: find it in the distro's /etc/passwd (booting the
// distro if needed), then list it. The result's `path` is the resolved home.
void loader_request_wsl_home(Loader* loader, const std::wstring& root, const std::wstring& distro, uint32_t uid,
                             uint64_t generation);

// Stops the worker. Waits at most ~500 ms: if the worker is stuck in a system call
// that ignores cancellation, it is abandoned (the process is exiting anyway).
void loader_stop(Loader* loader);
