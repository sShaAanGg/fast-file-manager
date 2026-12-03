#pragma once
// Folder loader: one dedicated worker thread (decision 0002).
//
//   UI thread                         loader thread
//   loader_request(LoadRequest) ────► list_directory + sort_entries
//                                     PostMessage(notify, WM_APP_LOAD_RESULT, 0, FolderLoad*)
//   WM_APP_LOAD_RESULT ◄───────────── (result ownership passes to the UI thread)
//
// The request and result types are model/navigator's (decision 0009): the navigator decides
// what to load and applies the result; this file only runs it on another thread.
//
// "Latest wins": the request slot holds only the newest request; older ones that
// were never started are dropped. A request arriving while the worker is busy with
// an older one also cancels that one's blocking I/O (CancelSynchronousIo), so a
// stuck network/WSL path doesn't hold up the next navigation.

#include <windows.h>

#include "model/navigator.h"

// Posted to the notify window. lParam = FolderLoad*; the receiver owns it and must delete it.
constexpr UINT WM_APP_LOAD_RESULT = WM_APP + 1;

struct Loader;

// Starts the worker thread. Results are posted to `notify`. Returns null on failure.
Loader* loader_start(HWND notify);

// Asks for `request.path` to be listed. Generations must increase with every call.
// With `request.wsl_distro` set, first finds that distro's home folder in its /etc/passwd
// (booting the distro if needed) and lists that; the result's `path` is the resolved home.
void loader_request(Loader* loader, const LoadRequest& request);

// Stops the worker. Waits at most ~500 ms: if the worker is stuck in a system call
// that ignores cancellation, it is abandoned (the process is exiting anyway).
void loader_stop(Loader* loader);
