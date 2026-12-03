#pragma once
// Launches files on short-lived threads, one per file (decision 0007, A2): a slow or stuck launch
// never freezes the window and never holds up the next one.
//
//   UI thread                          launcher thread (one per file)
//   launcher_open(path) ── copies ──►  CoInitializeEx (STA)
//                                      shell_open / shell_open_with
//   WM_APP_LAUNCH_FAILED ◄──────────── PostMessage on failure (not on success or cancel), exit
//
// The threads only get copies of the paths and never touch the model.
//
// Most failures are reported by Windows itself ("Windows can't find…", no app for the file…):
// the shell shows its message and then returns ERROR_CANCELLED, which we don't report again.
// WM_APP_LAUNCH_FAILED is for the failures Windows stays silent about.

#include <windows.h>

#include <string>

// Posted to `notify` when a launch fails: wParam = error (Win32 code or HRESULT),
// lParam = std::wstring* path, which the receiver must delete.
constexpr UINT WM_APP_LAUNCH_FAILED = WM_APP + 2;

// Opens `path` in its default application. `notify` is also the owner of Windows' prompts.
// Returns false if the thread couldn't be started (rare; nothing is posted then).
bool launcher_open(HWND notify, const std::wstring& path);

// Shows the "Open with" dialog for `path`.
bool launcher_open_with(HWND notify, const std::wstring& path);
