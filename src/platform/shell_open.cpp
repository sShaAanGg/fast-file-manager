#include "platform/shell_open.h"

#include <shellapi.h>
#include <shlobj.h>

DWORD shell_open(HWND owner, const std::wstring& path, const std::wstring& folder) {
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    // NOASYNC: we're on a short-lived thread, so finish the launch before returning.
    sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_LOG_USAGE;
    sei.hwnd = owner;
    sei.lpVerb = nullptr;   // the default verb, usually "open"
    sei.lpFile = path.c_str();
    sei.lpDirectory = folder.empty() ? nullptr : folder.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&sei)) return ERROR_SUCCESS;
    return GetLastError();
}

DWORD shell_open_with(HWND owner, const std::wstring& path) {
    OPENASINFO info = {};
    info.pcszFile = path.c_str();
    // EXEC: open the file once chosen. ALLOW_REGISTRATION: show "Always use this app".
    info.oaifInFlags = OAIF_ALLOW_REGISTRATION | OAIF_REGISTER_EXT | OAIF_EXEC;
    const HRESULT hr = SHOpenWithDialog(owner, &info);
    if (SUCCEEDED(hr)) return ERROR_SUCCESS;
    if (HRESULT_FACILITY(hr) == FACILITY_WIN32) return HRESULT_CODE(hr);   // incl. ERROR_CANCELLED
    return (DWORD)hr;
}
