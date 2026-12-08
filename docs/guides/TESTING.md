# Testing

There are two kinds of tests ([0008](../decisions/0008-tests.md)):

```powershell
.\build.ps1 -Target ffm-tests -Run     # unit tests: a few seconds, no window
.\build.ps1 -Target ffm-tests -Run -- path_   # only tests whose name contains "path_"
.\build.ps1; .\tests\gui\run_all.ps1   # GUI tests: open real ffm windows, about a minute
```

## Unit tests

**Unit tests** (`tests\unit\*.cpp`) check the pure logic in `core`, `fs` and `model`: paths
(including WSL's case-sensitive names), history, sorting, the sidebar, `pinned.txt` parsing. Each
failure prints `file:line`, the check and both values, and the exit code is 1 if anything failed.
Run them before committing changes to those folders; CI also runs them on every push to `main`,
and the release workflow refuses to publish if one fails. The debug build runs them under
[AddressSanitizer](DEBUGGING.md#reading-an-addresssanitizer-report).

A test is a function in any `tests\unit\*.cpp` file; it registers itself, so there is no list to
update (re-run `-CompileDb` after adding a file, for clangd; see
[Editor setup](../../BUILDS.md#editor-setup-clangd)):

```cpp
#include "fs/path.h"
#include "test.h"

TEST(path_parent_of_a_drive_root_is_none) {
    std::wstring parent;
    CHECK(!path_parent(L"C:\\", parent));
    CHECK_EQ(path_display_name(L"C:\\Windows"), L"Windows");
}
```

## GUI tests

**GUI tests** (`tests\gui\*.ps1`) start the real `ffm.exe`, drive it with window messages, and check
the title, address bar, status line, button states and `pinned.txt`. They need your desktop: don't
use the mouse or keyboard over their windows while they run. Run them before committing UI changes.

- `run_all.ps1` runs `navigation.ps1`, `controls.ps1`, `sidebar.ps1`, `selection.ps1`, `keyboard.ps1` and `opening.ps1`; each can also run alone.
- `-Exe build\release\ffm.exe` tests another build (default: the debug build, so ASan reports
  count as failures). `-SkipWsl` skips the steps that open WSL folders (they may boot a distro).
- They always set `FFM_CONFIG_DIR` to a fresh folder, so your real pins are never touched
  (see [below](#testing-without-touching-your-pinned-folders)).
- Screenshots for what only a human can judge (scrolling, drawing) go to
  `%TEMP%\ffm-gui-tests\<script>\`.

## Trying things by hand

### Testing light and dark themes

`ffm.exe` follows the Windows app theme (Settings → Personalization → Colors → *Choose your mode*)
and switches live when it changes. To try one theme without changing your Windows setting, start it
with an override:

```powershell
$env:FFM_THEME = 'light'    # or 'dark'
.\build\debug\ffm.exe
Remove-Item Env:FFM_THEME
```

High contrast (Settings → Accessibility → Contrast themes) overrides both and uses the system colors.

### Testing without touching your pinned folders

`ffm.exe` keeps its pins in `%APPDATA%\ffm\pinned.txt`. To experiment (or run automated tests)
without changing them, point it at another folder:

```powershell
$env:FFM_CONFIG_DIR = "$env:TEMP\ffm-test"   # pinned.txt is read from / written to here
.\build\debug\ffm.exe
Remove-Item Env:FFM_CONFIG_DIR
```

Delete that folder's `pinned.txt` to see the first-run defaults again.
