#pragma once
// Text formatting helpers shared by the UI and tools.

#include <windows.h>
#include <stdint.h>

#include <string>

// 19327 -> "19,327"
std::wstring format_count(uint64_t n);

// Explorer-style size column: always KB, rounded up ("0 KB", "1 KB", "4,096 KB").
std::wstring format_size_kb(uint64_t bytes);

// FILETIME ticks (UTC) -> local short date + short time in the user's locale.
// Returns "" for 0.
std::wstring format_filetime(uint64_t filetime_ticks);

// System message for a Win32 error code, without the trailing newline.
std::wstring format_win32_error(DWORD err);
