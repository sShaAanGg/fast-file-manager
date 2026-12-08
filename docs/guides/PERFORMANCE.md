# Performance

Two different questions, two builds:

- **Where does the time go?** Profile the **profile** build ([Profiling](#profiling)).
- **How fast is it?** Time the **release** build ([Benchmarking](#benchmarking)).

Never time or profile the debug build: no optimization and AddressSanitizer make it several times
slower, in uneven ways (see the [rules](../../BUILDS.md#using-the-builds)).

## Profiling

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
2. **Trace → Configure Symbol Paths:** add your clone's `build\profile` folder (e.g. `C:\Projects\fast-file-manager\build\profile`).
3. **Trace → Load Symbols.**
4. In the graph explorer, open **Computation → CPU Usage (Sampled)**, filter to your program (e.g. `ffm-bench.exe`), and
   expand the **Stack** column.

WPA can also show disk and file-system activity (add the `FileIO` profile to `wpr -start`). That will
matter when investigating slow WSL folders, where the time is spent waiting rather than computing.

## Benchmarking

```powershell
.\build.ps1 -Config release
.\build\release\ffm-bench.exe C:\Windows\WinSxS --repeat 10
```

- **Report the median** from `--repeat`: the minimum is over-optimistic and the maximum is usually
  a hiccup somewhere else on the machine.
- **Run 1 is often a "cold" read**: the folder isn't in the OS file cache yet, so it is slower,
  especially on WSL paths (about 50 ms cold vs 3 ms warm for `/usr/bin`). Users feel cold reads too,
  so look at both.
- Compare API options with `--standard` and `--no-large-fetch` (the
  [README](../../README.md#ffm-benchexe-the-listing-benchmark) lists the options and sample numbers).
- Close heavy programs while benchmarking, and compare numbers taken on the same machine only.

## Troubleshooting

| Symptom | Cause | Fix |
|---|---|---|
| Profiler shows addresses or `ffm-bench.exe!0x…` instead of names | PDB missing or from a different build | Rebuild the profile config; keep each `.exe` and its `.pdb` together |
| Profiler shows almost nothing | The run was too short | Use `--repeat` so the run lasts several seconds |
| `wpr` says access denied | WPR needs admin | Use an elevated terminal, or use Very Sleepy instead |
| Timing numbers jump around a lot | Cold cache, other programs, or a debug build | Use release, `--repeat 10`, look at the median |
