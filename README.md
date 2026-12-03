# fast-file-manager

A fast, native file manager for Windows 11, written in C-style C++ against the Win32 API,
with first-class support for WSL paths (`\\wsl.localhost\<distro>\...`).

> **Status:** a window you can browse folders in (local drives, network and WSL paths) with
> back/forward/up, an address bar, a sidebar of pinned folders and WSL distros, and light/dark
> themes that follow Windows. Selection and keyboard navigation come next.

## Prerequisites

The only dependency is **llvm-mingw**, a portable Clang toolchain. No installer and no
admin rights needed.

1. Go to <https://github.com/mstorsjo/llvm-mingw/releases> and download the latest
   **`llvm-mingw-<date>-ucrt-x86_64.zip`**.
   - `ucrt` = modern Windows C runtime (pick this, not `msvcrt`)
   - `x86_64` = runs on a 64-bit Intel/AMD PC
   - `.zip` = the Windows build (the `ubuntu-*.tar.xz` files are for Linux)
2. Unzip it anywhere, e.g. `C:\Development\llvm-mingw-<date>-ucrt-x86_64`.
3. Add its `bin` folder to your **user** PATH:
   Start → *"Edit environment variables for your account"* → `Path` → **New**.
4. Open a **new** terminal and check:

   ```powershell
   clang++ --version
   ```

> `build.ps1` also finds the toolchain without PATH if it is unzipped under
> `C:\Development\llvm-mingw-*`.

## Build

From the project root, in PowerShell:

```powershell
.\build.ps1        # debug build of all programs -> build\debug\
```

There are two programs (`ffm.exe`, the file manager; `ffm-bench.exe`, the listing benchmark) and
three builds (`debug`, `profile`, `release`). **[docs/BUILDS.md](docs/BUILDS.md)** explains
when to use each one, how to read AddressSanitizer reports, how to debug with lldb, how to profile,
and how to fix build problems.

## Run

### ffm.exe, the file manager

```powershell
.\build\release\ffm.exe                     # opens your user folder
.\build\release\ffm.exe C:\Windows          # opens a given folder
```

| Action | How |
|--------|-----|
| Open a folder | Double-click it |
| Go to a path | Type it in the address bar and press Enter (`%USERPROFILE%`-style variables work); Esc cancels |
| Focus the address bar | Ctrl+L, Alt+D or F4 |
| Back / Forward | ← / → buttons, Alt+← / Alt+→, Backspace (back), mouse side buttons |
| Up one level | ↑ button or Alt+↑ |
| Refresh | F5 |
| Pin / unpin the current folder | ☆ button at the right of the address bar |
| Open a pinned folder or WSL distro | Click it in the sidebar |
| Unpin from the sidebar | Right-click the pinned folder → *Unpin* |
| Reload the WSL distro list | F5 |

**Sidebar.** *Pinned* starts with Explorer's defaults (Desktop, Downloads, Documents, Pictures, your
user folder). Pins are saved in `%APPDATA%\ffm\pinned.txt`, one path per line, and you can edit it
by hand. *WSL* lists each installed distro (read from the registry, so starting `ffm` never boots
one) with its root and its home folder. The first click on *Home* finds your Linux home folder and
boots the distro if it isn't running.
| Scroll | Mouse wheel or scrollbar |

The status line shows how long the last folder took to list and sort. The window follows your
Windows light/dark setting and switches live when you change it.

### ffm-bench.exe, the listing benchmark

```powershell
.\build\debug\ffm-bench.exe C:\Windows\System32
.\build\debug\ffm-bench.exe \\wsl.localhost\Ubuntu\usr\bin --print
```

`ffm-bench.exe <directory> [options]`:

| Option | Effect |
|--------|--------|
| `--repeat N` | List the folder N times and report min/median/max |
| `--print` | Print every entry (folders first, sorted by name) |
| `--standard` | Use `FindExInfoStandard` instead of `FindExInfoBasic` (also generates 8.3 short names) |
| `--no-large-fetch` | Don't pass `FIND_FIRST_EX_LARGE_FETCH` |

Sample results (release build, warm cache, median of 10 runs; see
[docs/BUILDS.md](docs/BUILDS.md#benchmarking) for how to benchmark):

| Folder | Entries | Basic + LARGE_FETCH | Standard, no LARGE_FETCH |
|--------|---------|---------------------|--------------------------|
| `C:\Windows\System32` | 4,827 | 1.25 ms | 1.71 ms |
| `C:\Windows\WinSxS` | 19,327 | 8.0 ms | 37.1 ms |
| `\\wsl.localhost\Ubuntu\usr\bin` | 1,064 | 3.1 ms | 4.2 ms |

## Roadmap

0. **Milestone 1 (done):** CLI directory lister with timing
1. GUI with a custom Direct2D file list ([0001](docs/decisions/0001-custom-direct2d-file-list.md)):
   - **2.1 (done):** window, list (name, date, size), scrolling, address bar, back/forward/up,
     background loading ([0002](docs/decisions/0002-directory-loading-on-dedicated-worker-thread.md))
   - 2.2: selection and keyboard navigation
   - 2.3: column headers: click to sort, drag to resize
   - 2.4: accessibility (UI Automation, high contrast)
2. Open files with their default app
3. Copy / move / delete / rename (incl. inline rename), via `IFileOperation`
4. WSL distros in a sidebar, then a helper inside WSL to bypass slow 9P access

Later: tabs, thumbnails, search, shell context menu.

## Releases

Pushing a version tag builds the release config on GitHub Actions and publishes a GitHub release
([.github/workflows/release.yml](.github/workflows/release.yml)):

```powershell
git tag v0.1.0
git push origin v0.1.0
```

The release contains `ffm-<tag>-windows-x64.zip` (`ffm.exe`, `ffm-bench.exe`, README, LICENSE), the bare
`ffm.exe`, and `SHA256SUMS.txt`. Tags with a hyphen (`v0.2.0-beta.1`) become pre-releases.

## Setup troubleshooting

| Problem | Fix |
|---------|-----|
| *"running scripts is disabled on this system"* | `powershell -ExecutionPolicy Bypass -File .\build.ps1` |
| `clang++ not found` | Add llvm-mingw's `bin` to PATH and open a new terminal (see Prerequisites) |

Problems with the built program (missing DLLs, debugger, profiler) are covered in
[docs/BUILDS.md](docs/BUILDS.md#troubleshooting).

## Project layout

```
build.ps1                 build script (debug / profile / release; ffm / ffm-bench)
src/main.cpp              ffm.exe entry point
src/core/timer.h          QueryPerformanceCounter timer
src/core/format.*         number / size / date / error-message formatting
src/fs/dir_list.*         directory enumeration (FindFirstFileExW), long-path + UNC/WSL handling
src/fs/path.*             path normalize / join / parent (drive, UNC and WSL roots)
src/model/folder_model.*  what's shown: entries, state, back/forward history, Explorer-style sort
src/model/sidebar.*       sidebar data: pinned folders, WSL entries, current item
src/platform/known_folders.*  Desktop/Downloads/... and %APPDATA% via Windows known folders
src/platform/wsl.*        WSL distros from the registry; home folder from /etc/passwd
src/app/pins_file.*       load/save %APPDATA%\ffm\pinned.txt
src/ui/sidebar.*          the sidebar control
src/ui/popup_menu.*       context menu (dark-aware)
src/ui/d2d.*              shared Direct2D/DirectWrite setup and D2DSurface helper for all custom controls
src/ui/button.*           icon button (Windows icon font), with hover/pressed/disabled/checked states
src/ui/scrollbar.*        slim scrollbar that widens on hover
src/ui/theme.*            light / dark / high-contrast palettes, following Windows
src/ui/file_list.*        the custom Direct2D/DirectWrite file list
src/ui/main_window.*      main window: buttons, address bar, status line, keyboard shortcuts
src/app/loader.*          dedicated loader thread (decision 0002)
src/app/app.*             wiring: navigation, results, message loop
src/app/ffm.rc, .manifest per-monitor DPI, long paths, themed controls
tools/bench_list.cpp      ffm-bench.exe entry point
docs/BUILDS.md         using the builds: debugging, profiling, benchmarking
docs/decisions/        architecture decision records
```

The code is organized in layers (`core → fs → model → ui/platform → app`); see
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for diagrams of the modules, threads and how a folder is
loaded, and [docs/decisions/](docs/decisions/) for why it's built this way.

## License

[MIT](LICENSE)
