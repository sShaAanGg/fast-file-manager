#pragma once
// Opening files with applications through the Windows shell (decision 0007).
//
// Both calls can block for seconds (slow network or WSL paths, SmartScreen, slow handlers, the
// Open with dialog itself), so the app calls them on a launcher thread, never the UI thread.
// The calling thread must have COM initialized.

#include <windows.h>

#include <string>

// Opens `path` in its default application (the file's default verb), with `owner` as the parent
// of any window Windows shows (e.g. "How do you want to open this file?" when nothing is
// associated). The app starts in `folder` (the file's folder, as from Explorer; empty: unset).
// Returns ERROR_SUCCESS, ERROR_CANCELLED if the user cancelled a prompt or Windows already showed
// its own error message, or the error.
DWORD shell_open(HWND owner, const std::wstring& path, const std::wstring& folder);

// Shows Windows' own "How do you want to open this file?" dialog for `path` and opens it with the
// app chosen. Returns ERROR_SUCCESS, ERROR_CANCELLED, or the error (a Win32 code, or an HRESULT).
DWORD shell_open_with(HWND owner, const std::wstring& path);
