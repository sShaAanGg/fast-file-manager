# 0009. Split `app.cpp`: navigation and places become pure `model/` modules that return outcomes

- **Status:** Accepted
- **Date:** 2026-12-03
- **Decided by:** project architect

## Context

`app/app.cpp` (~305 lines) holds one `App` struct that does five jobs:

1. **Navigation:** back/forward history, the generation counter, requests to the loader, applying
   loader results, the delayed "Loading…" indicator.
2. **Places:** pinned folders, WSL distros, the sidebar model.
3. **Screen sync:** title, address bar, ☆/★, back/forward/up buttons, sidebar highlight, status line.
4. **Lifecycle:** startup, the message loop, shutdown.
5. **Opening files** ([0007](0007-opening-files-and-folders.md)), which is about to be added, together
   with selection and keyboard handling.

None of this can be unit-tested ([0008](0008-tests.md)), because it is all mixed with `HWND` calls.
Navigation and places depend on each other in five places:

| # | Interaction |
|---|-------------|
| 1 | A sidebar click navigates; a WSL *Home* item also needs the distro name and default uid |
| 2 | A resolved WSL home folder is remembered by places and the sidebar is rebuilt |
| 3 | Every navigation updates the sidebar highlight and the ☆/★ button |
| 4 | Pinning and unpinning read the current folder |
| 5 | F5 reloads the distro list and refreshes the folder |

## Options considered

- A1. **Callbacks:** separate modules that call each other through function pointers or listener
  interfaces. The five interactions still exist but are hidden behind registrations.
- **A2. Return outcomes (chosen):** separate modules that never call each other. Each function takes
  plain inputs, changes its own state and returns a plain struct saying what happened. `app.cpp`
  reads the outcome and does the follow-up, so every interaction is one visible line there.
- B. **Modules update the UI themselves:** fewest lines, but `ui/` calls spread into logic modules,
  against [0003](0003-layered-module-layout.md), and nothing can be tested without a window.
- C. **One `AppState` struct with grouped free functions:** smallest change, but every function can
  still touch every field, so the interactions stay implicit.

Sub-question: **where the modules live.** `app/` (simpler: the navigator can call the loader
directly) vs **`model/` (chosen)**: the navigator returns a load *request* instead of making it, so
navigation and places are pure logic, obey 0003 rule 2, and are covered by `ffm-tests`.

## Decision

1. **New modules:**

   ```
   model/navigator.*   folder model + history + generation; returns LoadRequest / NavOutcome
   model/places.*      pins + distros + sidebar model; returns PlaceTarget
   app/launcher.*      opening files (0007): short-lived threads over platform/shell_open
   app/app.cpp         owns Navigator, Places, the loader, the window; coordinates; sync_screen()
   ```

   `model/folder_model.*` and `model/sidebar.*` stay as the data types and pure helpers the two new
   modules are built on. Parsing `pinned.txt` text (0008) moves into `model/` next to `places`.

2. **Rules for `navigator` and `places`:**
   - They never include each other, `app/`, `ui/` or `platform/`. `app.cpp` is the only place they meet.
   - No `HWND`, timers, threads, registry or file access. Inputs are plain data (a path, a distro list
     read by `app/` from `platform/wsl`, the text of `pinned.txt`); outputs are plain structs.
   - An outcome says **what happened**, never what to do about it (`Loaded`, `resolved_wsl_home`),
     so `app.cpp` decides the follow-up.

3. **The loader's result type moves to `model/`.** `app/loader` still owns the thread and posts
   `WM_APP_LOAD_RESULT`, but the data it delivers (generation, path, entries, error, timings, resolved
   WSL distro) is a `model/` struct, so the navigator can consume it without including `app/`.

4. **Shape of the API** (names may change during implementation; the pattern may not):

   ```cpp
   // model/navigator.h
   struct LoadRequest { uint64_t generation; std::wstring path;          // folder to list, or
                        bool wsl_home; std::wstring distro; uint32_t uid; };  // a WSL home to resolve
   bool navigator_go(Navigator& nav, const std::wstring& raw_path, NavKind kind, LoadRequest& out);
   void navigator_go_wsl_home(Navigator& nav, const std::wstring& root, const std::wstring& distro,
                              uint32_t uid, LoadRequest& out);
   struct NavOutcome { enum Kind { Stale, Loaded, Failed } kind; bool new_folder;
                       std::wstring resolved_wsl_home_distro; /* + facts for the status line */ };
   NavOutcome navigator_apply(Navigator& nav, FolderLoad& result);
   bool navigator_loading_timeout(Navigator& nav);   // true if "Loading…" should now show

   // model/places.h
   struct PlaceTarget { std::wstring path; bool wsl_home; std::wstring distro; uint32_t uid; };
   bool places_target(const Places& p, size_t item, PlaceTarget& out);
   void places_set_distros(Places& p, std::vector<SidebarDistro> fresh);   // keeps resolved homes
   void places_wsl_home_resolved(Places& p, const std::wstring& distro, const std::wstring& home);
   bool places_toggle_pin(Places& p, const std::wstring& path);            // true if now pinned
   bool places_unpin_item(Places& p, size_t item, std::wstring& unpinned);
   ```

5. **`app.cpp` follows one pattern per event:** window event → call `navigator_*` / `places_*` → act on
   the result (send the load request, save pins, tell the other module) → `sync_screen()`.
   For example, interaction 2:

   ```cpp
   NavOutcome o = navigator_apply(nav, *result);
   if (!o.resolved_wsl_home_distro.empty())
       places_wsl_home_resolved(places, o.resolved_wsl_home_distro, nav.model.path);
   sync_screen(...);
   ```

6. **`sync_screen()` replaces `update_chrome()`** and is the only code that calls `main_window_set_*`.
   It recomputes title, address bar, ☆/★, nav buttons, sidebar highlight and status line from the
   current state, so a new feature cannot forget one and the order of updates doesn't matter.
   Timers (the 200 ms "Loading…" delay) stay in `app.cpp`; only the decision is in the navigator.

7. **Selection and keyboard state** added next (0007) belong to the navigator's folder model, e.g.
   restoring the selection after Up / Back / F5 is a navigator rule with a unit test.

## Consequences

- Navigation and places get unit tests in `tests/unit/` (history, stale results, WSL home flow,
  pin toggling, distro reload keeping resolved homes), checked before and after each refactor.
- The five interactions are readable in one file; `app.cpp` becomes a coordinator, not a holder of
  logic, but it still grows by a few lines with each new kind of outcome. That is accepted.
- Outcome structs must stay small and factual; if one starts carrying instructions, the logic belongs
  back in the module.
- Moving the loader's result type to `model/` makes `app/loader` depend on `model/`, which 0003 allows.
- The split is done in the checkpoint (after tests and shared control code) as a change with no visible
  behaviour change, verified with `ffm-tests` and the GUI scripts.
