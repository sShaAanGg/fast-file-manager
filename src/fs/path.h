#pragma once
// Path helpers for folder navigation. Paths are Windows paths: drive ("C:\..."),
// UNC ("\\server\share\..."), including WSL ("\\wsl.localhost\<distro>\...").
//
// A *normalized* path is absolute, uses '\', and has no trailing separator
// except for a drive root ("C:\"). A UNC root has none ("\\server\share").

#include <string>

// Makes `in` absolute and normalized. Accepts relative paths, '/', trailing
// separators, surrounding quotes and a bare drive ("C:"). Returns false if the
// path is empty or can't be resolved.
bool path_normalize(const std::wstring& in, std::wstring& out);

// dir + '\' + name (no doubled separator).
std::wstring path_join(const std::wstring& dir, const std::wstring& name);

// Parent of a normalized path. Returns false for a root ("C:\", "\\server\share").
bool path_parent(const std::wstring& path, std::wstring& parent);

// Last component of a normalized path, or the whole path for a root.
std::wstring path_display_name(const std::wstring& path);

// True if `path` is inside a WSL distro (\\wsl.localhost\... or \\wsl$\...).
bool path_is_wsl(const std::wstring& path);

// Compares two normalized paths the way the file system does: case-insensitively, except
// inside a WSL distro, where Linux names are case-sensitive (only the
// "\\wsl.localhost\<distro>" root is compared case-insensitively).
bool path_equal(const std::wstring& a, const std::wstring& b);
