#pragma once
// Pinned folders on disk (decision 0006): %APPDATA%\ffm\pinned.txt, UTF-8, one path per line.

#include "model/sidebar.h"

// Loads the pins. If the file doesn't exist (first run) or can't be read, fills in the
// default pins instead. An existing but empty file means "no pins" and is respected.
void pins_load(PinnedFolders& pins);

// Writes the pins (creating the folder if needed). Returns false on failure.
bool pins_save(const PinnedFolders& pins);
