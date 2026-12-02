#pragma once
// Windows known folders (Desktop, Downloads, ...), resolved by Windows so that
// redirection (e.g. OneDrive "Documents") is respected.

#include <string>
#include <vector>

// Explorer's default Quick Access folders, in order: Desktop, Downloads, Documents,
// Pictures, the user folder. Folders that can't be resolved are skipped.
std::vector<std::wstring> known_folders_default_pins();

// %APPDATA%\ffm (not created). FFM_CONFIG_DIR overrides it, for testing.
std::wstring known_folders_config_dir();
