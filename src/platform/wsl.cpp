#include "platform/wsl.h"

#include <stdlib.h>

#include <algorithm>
#include <string>

namespace {

const wchar_t kLxssKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Lxss";

std::wstring reg_string(HKEY key, const wchar_t* value) {
    wchar_t buf[512];
    DWORD size = sizeof(buf);
    if (RegGetValueW(key, nullptr, value, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) return std::wstring();
    return buf;
}

DWORD reg_dword(HKEY key, const wchar_t* value, DWORD fallback) {
    DWORD v = 0, size = sizeof(v);
    return RegGetValueW(key, nullptr, value, RRF_RT_REG_DWORD, nullptr, &v, &size) == ERROR_SUCCESS ? v : fallback;
}

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

}  // namespace

std::vector<WslDistro> wsl_list_distros() {
    std::vector<WslDistro> distros;
    HKEY lxss;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kLxssKey, 0, KEY_READ, &lxss) != ERROR_SUCCESS) return distros;
    const std::wstring default_id = reg_string(lxss, L"DefaultDistribution");

    wchar_t id[128];
    for (DWORD i = 0;; i++) {
        DWORD id_len = 128;
        if (RegEnumKeyExW(lxss, i, id, &id_len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        HKEY sub;
        if (RegOpenKeyExW(lxss, id, 0, KEY_READ, &sub) != ERROR_SUCCESS) continue;
        WslDistro d;
        d.name = reg_string(sub, L"DistributionName");
        d.default_uid = reg_dword(sub, L"DefaultUid", 0);
        const DWORD state = reg_dword(sub, L"State", 1);   // 1 = installed (others: installing, uninstalling)
        RegCloseKey(sub);
        if (d.name.empty() || state != 1) continue;
        if (_wcsicmp(id, default_id.c_str()) == 0) distros.insert(distros.begin(), d);
        else distros.push_back(d);
    }
    RegCloseKey(lxss);
    return distros;
}

std::wstring wsl_root_path(const std::wstring& distro) { return L"\\\\wsl.localhost\\" + distro; }

DWORD wsl_resolve_home(const std::wstring& distro, uint32_t uid, std::wstring& home) {
    const std::wstring root = wsl_root_path(distro);
    HANDLE f = CreateFileW((root + L"\\etc\\passwd").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return GetLastError();

    std::string data;
    char buf[16384];
    DWORD got = 0;
    DWORD err = ERROR_SUCCESS;
    for (;;) {
        if (!ReadFile(f, buf, sizeof(buf), &got, nullptr)) { err = GetLastError(); break; }
        if (got == 0) break;
        data.append(buf, got);
        if (data.size() > (4u << 20)) break;   // a passwd file is tiny; don't read forever
    }
    CloseHandle(f);
    if (err != ERROR_SUCCESS) return err;

    // Lines look like  name:password:uid:gid:gecos:home:shell
    size_t start = 0;
    while (start < data.size()) {
        size_t end = data.find('\n', start);
        if (end == std::string::npos) end = data.size();
        std::string line = data.substr(start, end - start);
        start = end + 1;

        std::vector<std::string> fields;
        for (size_t pos = 0;;) {
            size_t colon = line.find(':', pos);
            fields.push_back(line.substr(pos, colon == std::string::npos ? std::string::npos : colon - pos));
            if (colon == std::string::npos) break;
            pos = colon + 1;
        }
        if (fields.size() < 6 || fields[2].empty()) continue;
        char* stop = nullptr;
        unsigned long line_uid = strtoul(fields[2].c_str(), &stop, 10);
        if (*stop != '\0' || line_uid != uid) continue;

        std::wstring linux_home = utf8_to_wide(fields[5]);   // e.g. "/home/tom"
        if (linux_home.empty() || linux_home[0] != L'/') return ERROR_NOT_FOUND;
        std::replace(linux_home.begin(), linux_home.end(), L'/', L'\\');
        home = linux_home == L"\\" ? root : root + linux_home;
        return ERROR_SUCCESS;
    }
    return ERROR_NOT_FOUND;
}
