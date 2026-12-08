# Using the builds

`build.ps1` produces three builds of the same code. Each one answers a different question:

| I want to…                                      | Use       | Command                       | Guide |
|-------------------------------------------------|-----------|-------------------------------|-------|
| Find a crash or memory bug, step through code   | `debug`   | `.\build.ps1`                 | [Debugging](docs/guides/DEBUGGING.md) |
| Find out *where* the time goes                  | `profile` | `.\build.ps1 -Config profile` | [Performance](docs/guides/PERFORMANCE.md#profiling) |
| Measure *how fast* it is, or give it to someone | `release` | `.\build.ps1 -Config release` | [Performance](docs/guides/PERFORMANCE.md#benchmarking), [Shipping](#shipping) |

To check a change, see [Testing](docs/guides/TESTING.md).

Three rules worth remembering:

1. **Never time a debug build.** No optimization + AddressSanitizer makes it several times slower, in uneven ways.
2. **Never profile a debug build.** You would be optimizing code the compiler would have rewritten anyway.
3. **An `.exe` and its `.pdb` are a matched pair.** A PDB from a different build (even of the same source) gives wrong or missing function names.

---

## build.ps1 reference

```powershell
.\build.ps1 [-Config debug|profile|release] [-Target all|ffm|ffm-bench|ffm-tests] [-Run [--] <args>]
.\build.ps1 -CompileDb [-Config debug|profile|release]
```

| Parameter | Default | Meaning |
|-----------|---------|---------|
| `-Config` | `debug` | Which build to produce |
| `-Target` | `all`   | Which program to build |
| `-Run`    | off     | Run the program after a successful build (needs a single `-Target`); the remaining arguments are passed to it, and its exit code becomes the script's. A `--` before them is optional |
| `-CompileDb` | off  | Don't build: write `compile_commands.json` for clangd instead (see [Editor setup](#editor-setup-clangd)). Always covers every program; `-Config` picks whose flags it records |

The programs:

| Program | Entry point | Built from | What it is |
|---------|-------------|------------|------------|
| `ffm.exe` | `src\main.cpp` (+ `src\app\ffm.rc`) | all of `src\` | The file manager (GUI) |
| `ffm-bench.exe` | `tools\bench_list.cpp` | `src\core`, `src\fs` | Directory listing benchmark (command line) |
| `ffm-tests.exe` | `tests\unit\test_main.cpp` | `tests\unit`, `src\core`, `src\fs`, `src\model` | Unit tests (command line); see [Testing](docs/guides/TESTING.md) |

`ffm-bench` and `ffm-tests` are built only from the layers below the UI, so they also fail to
build if those layers ever start depending on window code
([0003](docs/decisions/0003-layered-module-layout.md), rule 2).

What the script does, in order:

1. Finds `clang++` (see the README's Prerequisites).
2. For each program, compiles its entry point plus its source folders in a single compiler call
   (there is no incremental build yet; the project is small enough that a full build takes a couple
   of seconds).
3. Writes `build\<config>\<program>.exe` (+ `<program>.pdb` for debug and profile).
4. For debug only, copies the runtime DLLs next to the exes (see
   [Debugging](docs/guides/DEBUGGING.md#the-debug-folder)).

Each config has its own folder, so building one never overwrites another. To start clean, delete
the `build` folder.

### What each config contains

|                                    | debug  | profile | release |
|------------------------------------|--------|---------|---------|
| Optimization                       | `-O0`  | `-O2`   | `-O2`   |
| `.pdb` (for Windows tools)         | yes    | yes     | no      |
| DWARF in the exe (for lldb)        | yes    | yes     | no      |
| AddressSanitizer                   | yes    | no      | no      |
| Frame pointers kept                | yes    | yes     | n/a     |
| `assert()` active                  | yes    | yes     | no (`NDEBUG`) |
| C++ runtime                        | DLLs copied alongside | static | static |

Why both PDB *and* DWARF? Windows profilers and debuggers read **PDB**. **lldb** reads DWARF, and
because llvm-mingw's startup code always puts a little DWARF in the exe, lldb looks *only* at DWARF
and ignores the PDB. Emitting both keeps both kinds of tools working.

### Editor setup (clangd)

Editors get code completion, go-to-definition and live errors from **clangd**, which ships with
llvm-mingw (`clangd.exe`, next to `clang++.exe`). clangd needs to know how each file is compiled,
which it reads from `compile_commands.json` in the project root. Generate it with:

```powershell
.\build.ps1 -CompileDb
```

This writes one entry per `.cpp` file, using the same compiler and flags as the build (so they
can't drift apart). It compiles nothing and takes about a second.

- **Re-run it when you add or remove a `.cpp` file, or change flags in `build.ps1`.** Editing
  code inside existing files doesn't need it. Headers need no entries; clangd uses the flags of a
  `.cpp` file that includes them.
- **It records the debug flags** unless you pass `-Config profile` or `-Config release`. The only
  difference clangd notices is `NDEBUG` in release, which turns `assert()` off.
- **Point your editor at llvm-mingw's `clangd.exe`**, not one from another LLVM install, so its
  version and headers match the compiler. For VS Code, install the *clangd* extension and set
  `clangd.path` to `C:\Development\llvm-mingw-...\bin\clangd.exe` (or leave it unset if
  llvm-mingw's `bin` is on PATH).
- The file holds absolute paths for your machine, so it's in `.gitignore`; each clone generates
  its own.
- **In VS Code, don't run Microsoft's *C/C++* extension's IntelliSense alongside clangd**: the two
  report conflicting errors. The clangd extension offers to turn it off on first run; to do it by
  hand, set `"C_Cpp.intelliSenseEngine": "disabled"` (or uninstall the *C/C++* extension).

---

## Shipping

Each release exe is a single file. The C++ runtime is linked in, and the only DLLs it needs
(the `api-ms-win-crt-*` Universal C Runtime and `KERNEL32`) are part of every Windows 10/11 install.
Copy the exe anywhere and it runs. There's no PDB, so if you need to investigate a problem a user hit,
reproduce it with a profile build.

---

## Troubleshooting

Problems specific to one build are in its guide: [Debugging](docs/guides/DEBUGGING.md#troubleshooting),
[Performance](docs/guides/PERFORMANCE.md#troubleshooting).

| Symptom | Cause | Fix |
|---|---|---|
| Editor shows `'windows.h' file not found` or errors on `"core/…"` includes | No or stale `compile_commands.json`, or clangd isn't llvm-mingw's | Run `.\build.ps1 -CompileDb`, restart clangd, check the editor uses llvm-mingw's `clangd.exe` |
