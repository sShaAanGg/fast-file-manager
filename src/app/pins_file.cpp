#include "app/pins_file.h"

#include <windows.h>

#include <string>

#include "fs/path.h"
#include "platform/known_folders.h"

namespace {

std::wstring pins_path() {
    std::wstring dir = known_folders_config_dir();
    return dir.empty() ? std::wstring() : dir + L"\\pinned.txt";
}

void load_defaults(PinnedFolders& pins) {
    pins.paths.clear();
    for (const std::wstring& p : known_folders_default_pins()) {
        std::wstring norm;
        if (path_normalize(p, norm) && !pins_contains(pins, norm)) pins.paths.push_back(norm);
    }
}

}  // namespace

void pins_load(PinnedFolders& pins) {
    const std::wstring file = pins_path();
    HANDLE f = file.empty() ? INVALID_HANDLE_VALUE
                            : CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                          FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {   // first run (or unreadable): Explorer-style defaults
        load_defaults(pins);
        return;
    }
    std::string data;
    char buf[8192];
    DWORD got = 0;
    bool ok = true;
    while ((ok = ReadFile(f, buf, sizeof(buf), &got, nullptr) != FALSE) && got > 0) data.append(buf, got);
    CloseHandle(f);
    if (!ok) {
        load_defaults(pins);
        return;
    }
    std::wstring text;   // a UTF-8 BOM (Notepad) decodes to U+FEFF, which pins_parse skips
    if (!data.empty()) {
        int n = MultiByteToWideChar(CP_UTF8, 0, data.data(), (int)data.size(), nullptr, 0);
        text.resize(n);
        MultiByteToWideChar(CP_UTF8, 0, data.data(), (int)data.size(), &text[0], n);
    }
    pins_parse(text, pins);
}

bool pins_save(const PinnedFolders& pins) {
    const std::wstring file = pins_path();
    if (file.empty()) return false;
    CreateDirectoryW(known_folders_config_dir().c_str(), nullptr);   // fine if it exists

    const std::wstring text = pins_format(pins);
    std::string data;
    if (!text.empty()) {
        int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
        data.resize(n);
        WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), &data[0], n, nullptr, nullptr);
    }

    // Write a temp file, then replace: a crash mid-write never leaves a half-written pins file.
    const std::wstring tmp = file + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = data.empty() || (WriteFile(f, data.data(), (DWORD)data.size(), &written, nullptr) && written == data.size());
    CloseHandle(f);
    if (ok) ok = MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}
