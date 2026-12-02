# fast-file-manager

A fast, native file manager for Windows 11, written in C-style C++ against the Win32 API,
with first-class support for WSL paths (`\\wsl.localhost\<distro>\...`).

> **Status:** Milestone 1 done: a command-line tool that lists a single directory and reports
> how long it took. The GUI is next.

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
.\build.ps1                    # debug build (default)
.\build.ps1 -Config profile    # optimized + debug symbols, for profilers
.\build.ps1 -Config release    # optimized, single standalone exe
```

Output goes to `build\<config>\ffm.exe`. See **[docs/BUILDS.md](docs/BUILDS.md)** for when to use
each build, how to read AddressSanitizer reports, debugging with lldb, and profiling.

| Config    | Optimization | Debug symbols (`.pdb`) | AddressSanitizer | Notes |
|-----------|--------------|------------------------|------------------|-------|
| `debug`   | `-O0`        | yes                    | yes              | Runtime DLLs are copied next to the exe |
| `profile` | `-O2`        | yes                    | no               | Keeps frame pointers for readable profiler call stacks |
| `release` | `-O2`        | no                     | no               | Statically linked, no extra DLLs needed |

## Run

```powershell
.\build\debug\ffm.exe C:\Windows\System32
.\build\debug\ffm.exe \\wsl.localhost\Ubuntu\usr\bin --print

# or build and run in one step:
.\build.ps1 -Run -- C:\Windows\System32
```

Options:

| Option | Effect |
|--------|--------|
| `--repeat N` | List the folder N times and report min/median/max (run 1 is usually a cold cache) |
| `--print` | Print every entry (folders first, sorted by name) |
| `--standard` | Use `FindExInfoStandard` instead of `FindExInfoBasic` (also generates 8.3 short names) |
| `--no-large-fetch` | Don't pass `FIND_FIRST_EX_LARGE_FETCH` |

Use the **release** build for timing; debug builds run under AddressSanitizer and are much slower.

Sample results (release build, warm cache, median of 10 runs):

| Folder | Entries | Basic + LARGE_FETCH | Standard, no LARGE_FETCH |
|--------|---------|---------------------|--------------------------|
| `C:\Windows\System32` | 4,827 | 1.25 ms | 1.71 ms |
| `C:\Windows\WinSxS` | 19,327 | 8.0 ms | 37.1 ms |
| `\\wsl.localhost\Ubuntu\usr\bin` | 1,064 | 3.1 ms | 4.2 ms |

## Roadmap

0. **Milestone 1 (done):** CLI directory lister with timing
1. GUI: address bar, back/forward, details list (name, size, date)
2. Open files with their default app
3. Copy / move / delete / rename (via `IFileOperation`)
4. WSL distros in a sidebar, then a helper inside WSL to bypass slow 9P access

Later: tabs, thumbnails, search, shell context menu.

## Troubleshooting

| Problem | Fix |
|---------|-----|
| *"running scripts is disabled on this system"* | `powershell -ExecutionPolicy Bypass -File .\build.ps1` |
| `clang++ not found` | Add llvm-mingw's `bin` to PATH and open a new terminal (see Prerequisites) |
| Exe exits immediately with code `-1073741515` (`0xC0000135`) | A DLL is missing. Rebuild with `build.ps1`, which copies the needed DLLs for debug builds |

## Project layout

```
build.ps1           build script (debug / profile / release)
src/main.cpp        benchmark CLI entry point
src/core/timer.h    QueryPerformanceCounter timer
src/fs/dir_list.*   directory enumeration (FindFirstFileExW), long-path + UNC/WSL handling
```
