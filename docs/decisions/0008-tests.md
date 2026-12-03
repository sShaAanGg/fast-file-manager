# 0008. Unit tests as a third program; GUI test scripts in the repo

- **Status:** Accepted
- **Date:** 2026-12-03
- **Decided by:** project architect

## Context

So far the code has been checked by hand and by GUI test scripts that lived outside the repository,
so they weren't versioned and would be lost. Upcoming refactors (sharing control code, splitting
`app.cpp`), selection and performance work all need a safety net that anyone can run. The project
prefers minimal dependencies and a small C-style subset of C++.

## Options considered

- **a. A separate unit-test program, `ffm-tests.exe`, with a few hand-written `CHECK` macros, and the
  GUI scripts under `tests/gui/` (chosen).**
- b. Unit tests built into `ffm-bench.exe` behind a `--selftest` flag: no new program, but mixes
  benchmarking and testing.
- c. A test framework (doctest, Catch2): nicer output and discovery, but the project's first
  third-party dependency.

## Decision

1. **Layout:**
   ```
   tests/
   ├── unit/        *.cpp: one file per area tested, plus test.h with the CHECK macros
   └── gui/         *.ps1: scripts that drive the real window, plus run_all.ps1
   ```
2. **`ffm-tests.exe`** is a third program in `build.ps1` (`-Target ffm-tests`), built from
   `tests/unit/*.cpp` plus **`src/core`, `src/fs` and `src/model` only**. Like `ffm-bench`, it fails to
   build if those layers ever depend on window code ([0003](0003-layered-module-layout.md), rule 2).
   It runs every test, prints each failure with file and line, and exits non-zero if any failed.
3. **No test framework:** `test.h` provides `TEST(name)`, `CHECK(expr)` and `CHECK_EQ(a, b)` in a few
   dozen lines. Tests register themselves; there is nothing to list by hand.
4. **What is unit-tested:** pure logic in `core/`, `fs/` and `model/` (path handling including WSL case
   sensitivity, history, sorting, sidebar building, pin parsing). Code that needs to be testable is
   kept pure: for example, parsing `pinned.txt` text moves into `model/` and only file reading stays
   in `app/pins_file`.
5. **GUI scripts** (`tests/gui/*.ps1`) launch the real `ffm.exe`, drive it with window messages, check
   the title, status line and button states, and save screenshots. They **always** set
   `FFM_CONFIG_DIR` to a temporary folder so they never touch the user's real settings, and accept
   `-Exe` to run against any build (e.g. the ASan debug build).
6. **When tests run:** unit tests before every commit that changes `core/`, `fs/` or `model/`, and in
   the release workflow before publishing. GUI scripts need an interactive desktop, so they run on a
   developer machine (not in CI) before committing UI changes.

## Consequences

- Refactors can be checked by running the same tests before and after.
- A new pure function comes with a unit test; window code is covered by the GUI scripts instead.
- The release workflow builds and runs `ffm-tests.exe` and refuses to publish if it fails.
- GUI scripts are slower (they open real windows) and Windows-desktop-only; they are a developer tool,
  not a CI gate.
