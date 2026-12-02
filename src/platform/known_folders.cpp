#include "platform/known_folders.h"

#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>

static std::wstring known_folder(REFKNOWNFOLDERID id) {
    PWSTR path = nullptr;
    std::wstring result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &path))) result = path;
    CoTaskMemFree(path);   // required even on failure
    return result;
}

std::vector<std::wstring> known_folders_default_pins() {
    std::vector<std::wstring> pins;
    for (REFKNOWNFOLDERID id : { FOLDERID_Desktop, FOLDERID_Downloads, FOLDERID_Documents,
                                 FOLDERID_Pictures, FOLDERID_Profile }) {
        std::wstring p = known_folder(id);
        if (!p.empty()) pins.push_back(p);
    }
    return pins;
}

std::wstring known_folders_config_dir() {
    wchar_t forced[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"FFM_CONFIG_DIR", forced, MAX_PATH);
    if (n > 0 && n < MAX_PATH) return forced;
    std::wstring appdata = known_folder(FOLDERID_RoamingAppData);
    return appdata.empty() ? std::wstring() : appdata + L"\\ffm";
}
