#include "app/launcher.h"

#include <objbase.h>

#include "fs/path.h"
#include "platform/shell_open.h"

namespace {

struct Launch {
    HWND notify;
    std::wstring path;
    bool open_with;
};

DWORD WINAPI launch_thread(void* param) {
    Launch* job = (Launch*)param;
    // STA, as shell handlers expect; no OLE1 DDE (recommended for ShellExecuteEx callers).
    const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    std::wstring folder;
    path_parent(job->path, folder);   // the app starts in the file's folder
    const DWORD err = job->open_with ? shell_open_with(job->notify, job->path)
                                     : shell_open(job->notify, job->path, folder);
    if (SUCCEEDED(co)) CoUninitialize();

    if (err != ERROR_SUCCESS && err != ERROR_CANCELLED) {
        std::wstring* path = new std::wstring(std::move(job->path));
        // The window may already be gone (the app closed while this launch was slow).
        if (!PostMessageW(job->notify, WM_APP_LAUNCH_FAILED, (WPARAM)err, (LPARAM)path)) delete path;
    }
    delete job;
    return 0;
}

bool start(HWND notify, const std::wstring& path, bool open_with) {
    Launch* job = new Launch{ notify, path, open_with };
    HANDLE thread = CreateThread(nullptr, 0, launch_thread, job, 0, nullptr);
    if (!thread) {
        delete job;
        return false;
    }
    CloseHandle(thread);   // detached: it reports back by message, or not at all
    return true;
}

}  // namespace

bool launcher_open(HWND notify, const std::wstring& path) { return start(notify, path, false); }
bool launcher_open_with(HWND notify, const std::wstring& path) { return start(notify, path, true); }
