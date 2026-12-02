#pragma once
// WSL distributions (decision 0006).
//
// wsl_list_distros() only reads the registry: it never touches \\wsl.localhost, so it
// never boots a distro. wsl_resolve_home() reads the distro's /etc/passwd, which boots
// it if needed (seconds): call it on the loader thread only.

#include <windows.h>
#include <stdint.h>

#include <string>
#include <vector>

struct WslDistro {
    std::wstring name;        // e.g. "Ubuntu"
    uint32_t default_uid;     // Linux user id of the default user (0 = root)
};

// Installed distros from HKCU\Software\Microsoft\Windows\CurrentVersion\Lxss,
// the default distro first.
std::vector<WslDistro> wsl_list_distros();

// \\wsl.localhost\<name>
std::wstring wsl_root_path(const std::wstring& distro);

// Finds the home directory of `uid` in the distro's /etc/passwd and returns it as a
// Windows path (\\wsl.localhost\<name>\home\<user>). Returns ERROR_SUCCESS or a Win32
// error (ERROR_NOT_FOUND if the uid isn't listed). Blocking; boots the distro if needed.
DWORD wsl_resolve_home(const std::wstring& distro, uint32_t uid, std::wstring& home);
