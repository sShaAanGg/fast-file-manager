# 0003. Organize the code in layers with one-way dependencies

- **Status:** Accepted
- **Date:** 2026-12-02
- **Decided by:** project architect

## Context

The app is about to grow from one command-line tool into a GUI with a custom Direct2D list
([0001](0001-custom-direct2d-file-list.md)) and a dedicated loader thread
([0002](0002-directory-loading-on-dedicated-worker-thread.md)). The code layout should keep
performance-critical logic testable and benchmarkable without a window, keep threading in one place,
and let any layer be rewritten (in particular the UI) without touching the others.

## Options considered

- **By layer (chosen):** folders for core utilities, file system, model, platform/shell, UI and app
  wiring, with dependencies only pointing downward.
- By feature (`navigation/`, `file_list/`, `file_ops/`, …): everything for one feature together, but
  layering rules blur and rendering code ends up spread across features.

Sub-questions:

- **Where the loader thread lives:** `app/` (chosen) vs `fs/`. Putting it in `fs/` would make the file
  system layer depend on `HWND` and window messages.
- **The Milestone 1 command-line tool:** keep it as a second program, `ffm-bench.exe` (chosen), vs
  delete it.

## Decision

```
src/
  core/      timer, UTF-8/UTF-16 helpers, small utilities          -> nothing
  fs/        directory listing, later: file ops, folder watcher     -> core
  model/     FolderModel: entries, sort order, selection, history   -> core, fs (FileEntry type only)
  platform/  shell: open with default app, icons, IFileOperation    -> core
  ui/        main window, file list (Direct2D), address bar         -> core, model (read-only)
  app/       wiring: owns the model, loader thread, message loop    -> everything
  main.cpp   GUI entry point (ffm.exe)
tools/
  bench_list.cpp   directory listing benchmark (ffm-bench.exe)      -> core, fs
```

Rules:

1. **Dependencies point downward only:** `app → ui / platform → model → fs → core`.
   No layer includes a header from a layer above it.
2. **`fs/` and `model/` know nothing about windows:** no `HWND`, window messages or Direct2D.
   They are plain synchronous C++ that can be benchmarked and unit-tested without a window.
3. **Only `ui/` draws; only `app/` creates threads.** The loader thread from 0002 lives in `app/`.
4. **The model is changed only on the UI thread.** The loader produces plain data
   (`std::vector<FileEntry>`); `app/` applies it to the model.
5. **Each program is built from its entry point plus the shared layers:** `ffm.exe` from
   `src/main.cpp` + all of `src/`; `ffm-bench.exe` from `tools/bench_list.cpp` + `src/core`
   and `src/fs` only.

## Consequences

- A single feature (e.g. rename) touches several folders (`fs/`, `model/`, `ui/`); that is the
  accepted cost of clear layering.
- The UI can be rewritten or replaced without touching file system or model code.
- `ffm-bench.exe` stays a repeatable benchmark for the listing code, and because it links only
  `core` and `fs`, it also proves those layers have no UI dependencies.
- Unit tests for `model/` and `fs/` can be added later as further programs under `tools/` or
  `tests/` without a test framework.
- Violations of rule 1 aren't checked automatically yet; they are caught in review. A simple
  include check can be added to `build.ps1` later if needed.
