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
.\build.ps1                        # debug build of all programs -> build\debug\
.\build.ps1 -Target ffm-tests -Run # build and run the unit tests
.\build.ps1 -CompileDb             # (optional) write compile_commands.json for clangd in your editor
```

There are three programs (`ffm.exe`, the file manager; `ffm-bench.exe`, the listing benchmark;
`ffm-tests.exe`, the unit tests) and three builds (`debug`, `profile`, `release`).
**[BUILDS.md](BUILDS.md)** explains when to use each one and every `build.ps1` option. How-to guides
in [docs/guides/](docs/guides/) cover [testing](docs/guides/TESTING.md),
[debugging](docs/guides/DEBUGGING.md) (AddressSanitizer, lldb) and
[performance](docs/guides/PERFORMANCE.md) (profiling, benchmarking).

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
| Scroll | Mouse wheel or scrollbar |

**Sidebar.** *Pinned* starts with Explorer's defaults (Desktop, Downloads, Documents, Pictures, your
user folder). Pins are saved in `%APPDATA%\ffm\pinned.txt`, one path per line, and you can edit it
by hand. *WSL* lists each installed distro (read from the registry, so starting `ffm` never boots
one) with its root and its home folder. The first click on *Home* finds your Linux home folder and
boots the distro if it isn't running.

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
[Performance](docs/guides/PERFORMANCE.md#benchmarking) for how to benchmark):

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

## CI and releases

GitHub Actions ([.github/workflows/release.yml](.github/workflows/release.yml)) builds the release
config, runs the unit tests and a smoke test on every push to `main`, once a week, and from the
*Run workflow* button. Those runs publish nothing.

Pushing a version tag does the same and then publishes a GitHub release:

```powershell
git tag v0.1.0
git push origin v0.1.0
```

The release contains `ffm-<tag>-windows-x64.zip` (`ffm.exe`, `ffm-bench.exe`, README, LICENSE),
`ffm-<tag>-windows-x64.exe` (the bare `ffm.exe`), and `SHA256SUMS.txt`. Tags with a hyphen
(`v0.2.0-beta.1`) become pre-releases.

CI pins its llvm-mingw release in `LLVM_MINGW_VERSION` at the top of the workflow. To upgrade, change
it and push to `main`: that run downloads the new toolchain once and caches it, and later runs (tags
included) restore it from the cache. The old version's cache expires on its own after 7 days unused.

## Setup troubleshooting

| Problem | Fix |
|---------|-----|
| *"running scripts is disabled on this system"* | `powershell -ExecutionPolicy Bypass -File .\build.ps1` |
| `clang++ not found` | Add llvm-mingw's `bin` to PATH and open a new terminal (see Prerequisites) |

Problems with the built program are covered in each guide's Troubleshooting section:
[debugging](docs/guides/DEBUGGING.md#troubleshooting) (missing DLLs, ASan, lldb),
[performance](docs/guides/PERFORMANCE.md#troubleshooting) (profiler, timings); editor and clangd
problems in [BUILDS.md](BUILDS.md#troubleshooting).

## Project layout

```
fast-file-manager/
├── .github/workflows/
│   └── release.yml          CI on main; build and publish a GitHub release on a version tag
├── docs/
│   ├── ARCHITECTURE.md      modules, threads, and how a folder is loaded (diagrams)
│   ├── decisions/           architecture decision records (0001, 0002, ...)
│   └── guides/              how-to: TESTING, DEBUGGING, PERFORMANCE
├── src/
│   ├── main.cpp             ffm.exe entry point
│   ├── app/                 wiring: owns the state, threads and message loop
│   │   ├── app.*            coordinator: window events → navigator / places → loader, sync_screen
│   │   ├── launcher.*       opens files on short-lived threads, one per file (decision 0007)
│   │   ├── loader.*         dedicated folder-loading thread (decision 0002)
│   │   ├── pins_file.*      read/write %APPDATA%\ffm\pinned.txt (parsing is in model/sidebar)
│   │   └── ffm.rc, ffm.manifest   per-monitor DPI, long paths, themed controls
│   ├── core/
│   │   ├── format.*         number / size / date / error-message formatting
│   │   └── timer.h          QueryPerformanceCounter timer
│   ├── fs/
│   │   ├── dir_list.*       directory listing (FindFirstFileExW), long paths, UNC/WSL
│   │   └── path.*           normalize / join / parent / compare (drive, UNC and WSL roots)
│   ├── model/
│   │   ├── folder_model.*   what's shown: entries, selection, state, back/forward history, sort
│   │   ├── navigator.*      navigation rules: load requests, stale results, history (decision 0009)
│   │   ├── opening.*        what Open does with the selection: navigate, or which files (decision 0007)
│   │   ├── places.*         pins + WSL distros → sidebar; what a sidebar item opens (decision 0009)
│   │   ├── selection.*      selected rows and focus: clicks, keys, type-to-find, restore by name
│   │   └── sidebar.*        sidebar data: pinned folders (+ pinned.txt text), WSL entries, current item
│   ├── platform/
│   │   ├── known_folders.*  Desktop, Downloads, ... and %APPDATA% via Windows known folders
│   │   ├── shell_open.*     open a file in its default app, or with Windows' Open with dialog
│   │   └── wsl.*            WSL distros from the registry; home folder from /etc/passwd
│   └── ui/                  custom Direct2D controls (decisions 0004, 0005)
│       ├── button.*         icon button: hover / pressed / disabled / checked
│       ├── control.*        shared control plumbing: class registration, state, hover tracking
│       ├── d2d.*            shared Direct2D/DirectWrite setup, D2DSurface helper
│       ├── file_list.*      the file list
│       ├── main_window.*    main window: toolbar, address bar, status line, shortcuts
│       ├── popup_menu.*     context menu (dark-aware)
│       ├── scroll_view.*    vertical scrolling for the file list and sidebar (owns the position)
│       ├── scrollbar.*      slim scrollbar that widens on hover
│       ├── sidebar.*        pinned folders and WSL distros
│       └── theme.*          light / dark / high-contrast palettes, following Windows
├── tests/                   decision 0008
│   ├── unit/                ffm-tests.exe: test.h (TEST / CHECK macros), one *_test.cpp per area
│   └── gui/                 scripts that drive the real window; run_all.ps1 runs them all
├── tools/
│   └── bench_list.cpp       ffm-bench.exe entry point
├── BUILDS.md                the three builds and every build.ps1 option
├── build.ps1                build script (debug / profile / release; ffm / ffm-bench / ffm-tests; -CompileDb)
├── LICENSE
└── README.md
```

The code is organized in layers (`core → fs → model → ui/platform → app`); see
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for diagrams of the modules, threads and how a folder is
loaded, and [docs/decisions/](docs/decisions/) for why it's built this way.

## License

[MIT](LICENSE)
