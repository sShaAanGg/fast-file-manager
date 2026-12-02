#include "core/format.h"

#include <stdio.h>

std::wstring format_count(uint64_t n) {
    wchar_t digits[32];
    int len = swprintf(digits, 32, L"%llu", (unsigned long long)n);
    std::wstring out;
    out.reserve(len + len / 3);
    for (int i = 0; i < len; i++) {
        if (i > 0 && (len - i) % 3 == 0) out += L',';
        out += digits[i];
    }
    return out;
}

std::wstring format_size_kb(uint64_t bytes) {
    return format_count((bytes + 1023) / 1024) + L" KB";
}

std::wstring format_filetime(uint64_t t) {
    if (t == 0) return std::wstring();
    FILETIME ft;
    ft.dwLowDateTime  = (DWORD)t;
    ft.dwHighDateTime = (DWORD)(t >> 32);
    SYSTEMTIME utc, local;
    // SystemTimeToTzSpecificLocalTime applies the DST rule in effect *at that date*,
    // unlike FileTimeToLocalFileTime (which uses today's offset). Explorer does the same.
    if (!FileTimeToSystemTime(&ft, &utc) || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local))
        return std::wstring();

    wchar_t date[64], time[64];
    if (!GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &local, nullptr, date, 64, nullptr)) date[0] = 0;
    if (!GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &local, nullptr, time, 64)) time[0] = 0;
    return std::wstring(date) + L" " + time;
}

std::wstring format_win32_error(DWORD err) {
    wchar_t* msg = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, err, 0, (wchar_t*)&msg, 0, nullptr);
    if (!msg) return L"Unknown error";
    std::wstring s(msg);
    LocalFree(msg);
    while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n' || s.back() == L' ')) s.pop_back();
    return s;
}
