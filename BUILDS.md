# Using the builds

`build.ps1` produces three builds of the same code. Each one answers a different question:

| I want to…                                      | Use       | Command                       |
|-------------------------------------------------|-----------|-------------------------------|
| Find a crash or memory bug, step through code   | `debug`   | `.\build.ps1`                 |
| Find out *where* the time goes                  | `profile` | `.\build.ps1 -Config profile` |
| Measure *how fast* it is, or give it to someone | `release` | `.\build.ps1 -Config release` |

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
| `ffm-tests.exe` | `tests\unit\test_main.cpp` | `tests\unit`, `src\core`, `src\fs`, `src\model` | Unit tests (command line); see [Running the tests](#running-the-tests) |

`ffm-bench` and `ffm-tests` are built only from the layers below the UI, so they also fail to
build if those layers ever start depending on window code
([0003](docs/decisions/0003-layered-module-layout.md), rule 2).

What the script does, in order:

1. Finds `clang++` (see the README's Prerequisites).
2. For each program, compiles its entry point plus its source folders in a single compiler call
   (there is no incremental build yet; the project is small enough that a full build takes a couple
   of seconds).
3. Writes `build\<config>\<program>.exe` (+ `<program>.pdb` for debug and profile).
4. For debug only, copies the runtime DLLs next to the exes (see below).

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

### Running the tests

There are two kinds ([0008](docs/decisions/0008-tests.md)):

```powershell
.\build.ps1 -Target ffm-tests -Run     # unit tests: a few seconds, no window
.\build.ps1 -Target ffm-tests -Run -- path_   # only tests whose name contains "path_"
.\build.ps1; .\tests\gui\run_all.ps1   # GUI tests: open real ffm windows, about a minute
```

**Unit tests** (`tests\unit\*.cpp`) check the pure logic in `core`, `fs` and `model`: paths
(including WSL's case-sensitive names), history, sorting, the sidebar, `pinned.txt` parsing. Each
failure prints `file:line`, the check and both values, and the exit code is 1 if anything failed.
Run them before committing changes to those folders; CI also runs them on every push to `main`,
and the release workflow refuses to publish if one fails. The debug build runs them under
AddressSanitizer.

A test is a function in any `tests\unit\*.cpp` file; it registers itself, so there is no list to
update (re-run `-CompileDb` after adding a file, for clangd):

```cpp
#include "fs/path.h"
#include "test.h"

TEST(path_parent_of_a_drive_root_is_none) {
    std::wstring parent;
    CHECK(!path_parent(L"C:\\", parent));
    CHECK_EQ(path_display_name(L"C:\\Windows"), L"Windows");
}
```

**GUI tests** (`tests\gui\*.ps1`) start the real `ffm.exe`, drive it with window messages, and check
the title, address bar, status line, button states and `pinned.txt`. They need your desktop: don't
use the mouse or keyboard over their windows while they run. Run them before committing UI changes.

- `run_all.ps1` runs `navigation.ps1`, `controls.ps1`, `sidebar.ps1`, `selection.ps1`, `keyboard.ps1` and `opening.ps1`; each can also run alone.
- `-Exe build\release\ffm.exe` tests another build (default: the debug build, so ASan reports
  count as failures). `-SkipWsl` skips the steps that open WSL folders (they may boot a distro).
- They always set `FFM_CONFIG_DIR` to a fresh folder, so your real pins are never touched.
- Screenshots for what only a human can judge (scrolling, drawing) go to
  `%TEMP%\ffm-gui-tests\<script>\`.

---

## debug: finding bugs

```powershell
.\build.ps1 -Target ffm-bench -Run -- C:\Windows\System32
```

The `build\debug` folder contains:

```
ffm.exe, ffm.pdb                      the file manager
ffm-bench.exe, ffm-bench.pdb          the listing benchmark
ffm-tests.exe, ffm-tests.pdb          the unit tests
libclang_rt.asan_dynamic-x86_64.dll   AddressSanitizer runtime
libc++.dll                            C++ standard library (needed by the ASan runtime)
libunwind.dll                         stack unwinding (needed by libc++)
```

Keep these files together. If you copy a debug exe elsewhere on its own, it exits immediately with
code `-1073741515` (`0xC0000135`, "DLL not found").

### Reading an AddressSanitizer report

ASan stops the program at the **first** invalid memory access and prints a report to stderr. Here is a
real one, from writing one element past the end of `int arr[10]`:

```
==28784==ERROR: AddressSanitizer: stack-buffer-overflow on address 0x008bc96ff988 ...
WRITE of size 4 at 0x008bc96ff988 thread T0
    #0 0x7ff7ef2e15d2 in main C:\...\oob.c:4             <-- the line that did it
    #1 0x7ff7ef2e110c in WinMainCRTStartup+0x10c (...)

Address 0x008bc96ff988 is located in stack of thread T0 at offset 72 in frame
    #0 0x7ff7ef2e147f in main C:\...\oob.c:2

  This frame has 1 object(s):
    [32, 72) 'arr' (line 3) <== Memory access at offset 72 overflows this variable
SUMMARY: AddressSanitizer: stack-buffer-overflow C:\...\oob.c:4 in main
```

How to read it:

1. **First line:** the *kind* of bug (`stack-buffer-overflow`, `heap-buffer-overflow`,
   `heap-use-after-free`, `double-free`, …).
2. **`READ`/`WRITE of size N`:** what the code tried to do (here, write a 4-byte `int`).
3. **Frame `#0`:** the file and line that did it. Usually this is all you need.
4. **"located in…" section:** *whose* memory was hit (here, the variable `arr` declared on line 3).
   For heap bugs this section instead shows where the block was allocated (and freed).
5. The "shadow bytes" dump below the summary is ASan's internal bookkeeping; you can ignore it.

**ASan reports from `ffm.exe` (the GUI) go nowhere by default:** a GUI program has no console, so
the report is lost and the program just exits. Send reports to a file instead:

```powershell
$env:ASAN_OPTIONS = 'log_path=asan'      # writes asan.<pid> in the current folder
.\build\debug\ffm.exe
```

Use a **relative** path. ASan separates its options with `:`, so `log_path=C:\temp\asan` is
parsed as `log_path=C` plus garbage. ASan then refuses to start and the program exits with code 1
before opening a window.

ASan catches out-of-bounds reads/writes (stack, heap and globals), use-after-free, double-free and
use-after-return. It does **not** catch uninitialized reads, integer overflow or data races between
threads.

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

### Debugging with lldb

`lldb` ships with llvm-mingw. It works like the IntelliJ debugger, but from the command line:

```powershell
lldb build\debug\ffm-bench.exe -- C:\Windows
```

| lldb command | Short | What it does | IntelliJ equivalent |
|---|---|---|---|
| `breakpoint set -n list_directory` | `b list_directory` | Break when a function is entered | Breakpoint on a method |
| `breakpoint set -f dir_list.cpp -l 52` | `b dir_list.cpp:52` | Break at a file and line | Breakpoint on a line |
| `run` | `r` | Start the program (with the args after `--`) | Debug |
| `next` | `n` | Step over | F8 |
| `step` | `s` | Step into | F7 |
| `finish` | | Run until the current function returns | Shift+F8 |
| `continue` | `c` | Resume until the next breakpoint | F9 |
| `bt` | | Show the call stack | Frames panel |
| `frame variable` | `v` | Show all locals | Variables panel |
| `v dir` | | Show one variable | Hover |
| `p entries.size()` | | Evaluate an expression | Evaluate Expression |
| `quit` | `q` | Exit lldb | |

Things that can trip you up:

- **Variables look like garbage right at a function breakpoint**, e.g.
  `out=size=error: start of vector data begins after end pointer`. A function breakpoint stops
  *before* the function has set up its stack frame. Do one `n` and look again.
- **The profile build is harder to step through.** At `-O2`, functions get inlined and variables get
  optimized away, so stepping jumps around and `v` may show `<optimized out>`. Use the debug build
  for stepping.
- **Prefer a GUI?** llvm-mingw also ships `lldb-dap.exe`, which VS Code's "LLDB DAP" extension can use
  to debug with a normal breakpoint UI. That's optional; nothing in the project depends on it.

---

## profile: finding where the time goes

```powershell
.\build.ps1 -Config profile
```

This build is optimized like release (so the profile reflects reality) but keeps:

- **the `.pdb` file**, so the profiler can show function names and source lines instead of raw addresses;
- **frame pointers** (`-fno-omit-frame-pointer`), so the profiler can walk the call stack reliably
  and show *who called* the slow function.

### Give the profiler something to measure

A sampling profiler checks what the program is doing about every 1 ms. Listing a folder takes about
1–8 ms, which is far too short to say anything useful. Make the workload run for at least a few seconds:

```powershell
.\build\profile\ffm-bench.exe C:\Windows\WinSxS --repeat 500
```

### Option 1: Very Sleepy (simplest, no admin needed)

1. Download Very Sleepy (portable zip) and unzip it anywhere.
2. **File → Launch…**, choose `build\profile\ffm-bench.exe`, set the arguments (e.g.
   `C:\Windows\WinSxS --repeat 500`) and the working folder.
3. When the program finishes, the results open. Sort by **Inclusive** time to see which function
   (including everything it calls) costs the most, or by **Exclusive** time to see where the CPU is
   actually spent.
4. Double-click a function to see the time per source line.

Very Sleepy finds the `.pdb` automatically because it sits next to the `.exe`.

### Option 2: WPR + WPA (built into Windows, most powerful)

WPR (the recorder) is part of Windows 11. WPA (the analyzer) is a free download: "Windows Performance
Analyzer" in the Microsoft Store. **WPR needs an elevated (administrator) terminal.**

```powershell
wpr -start CPU                       # start recording (whole system)
.\build\profile\ffm-bench.exe C:\Windows\WinSxS --repeat 500
wpr -stop C:\temp\ffm.etl            # stop and save the trace
```

Then in WPA:

1. Open `ffm.etl`.
2. **Trace → Configure Symbol Paths:** add `C:\Projects\fast-file-manager\build\profile`.
3. **Trace → Load Symbols.**
4. In the graph explorer, open **Computation → CPU Usage (Sampled)**, filter to your program (e.g. `ffm-bench.exe`), and
   expand the **Stack** column.

WPA can also show disk and file-system activity (add the `FileIO` profile to `wpr -start`). That will
matter when investigating slow WSL folders, where the time is spent waiting rather than computing.

---

## release: measuring and shipping

```powershell
.\build.ps1 -Config release
.\build\release\ffm-bench.exe C:\Windows\WinSxS --repeat 10
```

### Benchmarking

- **Report the median** from `--repeat`: the minimum is over-optimistic and the maximum is usually
  a hiccup somewhere else on the machine.
- **Run 1 is often a "cold" read**: the folder isn't in the OS file cache yet, so it is slower,
  especially on WSL paths (about 50 ms cold vs 3 ms warm for `/usr/bin`). Users feel cold reads too,
  so look at both.
- Compare API options with `--standard` and `--no-large-fetch` (the README lists the options and
  sample numbers).
- Close heavy programs while benchmarking, and compare numbers taken on the same machine only.

### Shipping

Each release exe is a single file. The C++ runtime is linked in, and the only DLLs it needs
(the `api-ms-win-crt-*` Universal C Runtime and `KERNEL32`) are part of every Windows 10/11 install.
Copy the exe anywhere and it runs. There's no PDB, so if you need to investigate a problem a user hit,
reproduce it with a profile build.

---

## Troubleshooting

| Symptom | Cause | Fix |
|---|---|---|
| Debug `ffm.exe` exits at once with code 1, no window | `ASAN_OPTIONS` contains a `C:` path | Use a relative `log_path` (see "Reading an AddressSanitizer report") |
| Exit code `-1073741515` (`0xC0000135`) | A DLL next to the debug exe is missing | Rebuild with `build.ps1`, or keep the debug exe with its DLLs |
| lldb says `Breakpoint 1: no locations (pending)` | Exe built without DWARF (an old build, or a manual `clang` call with only `-gcodeview`) | Rebuild with `build.ps1` |
| Profiler shows addresses or `ffm-bench.exe!0x…` instead of names | PDB missing or from a different build | Rebuild the profile config; keep each `.exe` and its `.pdb` together |
| Profiler shows almost nothing | The run was too short | Use `--repeat` so the run lasts several seconds |
| `wpr` says access denied | WPR needs admin | Use an elevated terminal, or use Very Sleepy instead |
| Timing numbers jump around a lot | Cold cache, other programs, or a debug build | Use release, `--repeat 10`, look at the median |
| Editor shows `'windows.h' file not found` or errors on `"core/…"` includes | No or stale `compile_commands.json`, or clangd isn't llvm-mingw's | Run `.\build.ps1 -CompileDb`, restart clangd, check the editor uses llvm-mingw's `clangd.exe` |
