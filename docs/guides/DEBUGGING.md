# Debugging

Use the **debug** build (the default): no optimization, AddressSanitizer on, and both PDB and DWARF
debug info (see [What each config contains](../../BUILDS.md#what-each-config-contains)).

```powershell
.\build.ps1 -Target ffm-bench -Run -- C:\Windows\System32
```

## The debug folder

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

## Reading an AddressSanitizer report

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

## Debugging with lldb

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

## Troubleshooting

| Symptom | Cause | Fix |
|---|---|---|
| Debug `ffm.exe` exits at once with code 1, no window | `ASAN_OPTIONS` contains a `C:` path | Use a relative `log_path` (see [Reading an AddressSanitizer report](#reading-an-addresssanitizer-report)) |
| Exit code `-1073741515` (`0xC0000135`) | A DLL next to the debug exe is missing | Rebuild with `build.ps1`, or keep the debug exe with its DLLs |
| lldb says `Breakpoint 1: no locations (pending)` | Exe built without DWARF (an old build, or a manual `clang` call with only `-gcodeview`) | Rebuild with `build.ps1` |
