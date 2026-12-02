# fast-file-manager

A fast, native file manager for Windows 11, written in C-style C++ against the Win32 API,
with first-class support for WSL paths (`\\wsl.localhost\<distro>\...`).

> **Status:** Milestone 1 — a command-line tool that lists a single directory and reports
> how long it took. The GUI comes later.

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

Output goes to `build\<config>\ffm.exe`.

| Config    | Optimization | Debug symbols (`.pdb`) | AddressSanitizer | Notes |
|-----------|--------------|------------------------|------------------|-------|
| `debug`   | `-O0`        | yes                    | yes              | Runtime DLLs are copied next to the exe |
| `profile` | `-O2`        | yes                    | no               | Keeps frame pointers for readable profiler call stacks |
| `release` | `-O2`        | no                     | no               | Statically linked, no extra DLLs needed |

## Run

```powershell
.\build\debug\ffm.exe C:\Windows\System32
.\build\debug\ffm.exe \\wsl.localhost\Ubuntu\usr\bin

# or build and run in one step:
.\build.ps1 -Run -- C:\Windows\System32
```

## Troubleshooting

| Problem | Fix |
|---------|-----|
| *"running scripts is disabled on this system"* | `powershell -ExecutionPolicy Bypass -File .\build.ps1` |
| `clang++ not found` | Add llvm-mingw's `bin` to PATH and open a new terminal (see Prerequisites) |
| Exe exits immediately with code `-1073741515` (`0xC0000135`) | A DLL is missing. Rebuild with `build.ps1`, which copies the needed DLLs for debug builds |

## Project layout

```
build.ps1      build script (debug / profile / release)
src/main.cpp   program entry point
```
