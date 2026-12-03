# Architecture

A map of how the code is organized and how a folder gets from disk to screen. The *why* behind each
choice is in the [decision records](decisions/); this page is the *what*. It stays at the level of
modules and threads; read the files for function-level detail.

## Modules and threads

The code is split into layers whose dependencies only point downward
([0003](decisions/0003-layered-module-layout.md)). `ui/` never calls `app/` directly: it reports user
actions through the `MainWindowListener` interface and window messages. Only `app/` creates threads.

```mermaid
%%{init: {"flowchart": {"curve": "linear", "nodeSpacing": 60, "rankSpacing": 60}}}%%
flowchart TB
    APP["<b>app/</b><br/>App: coordinates, sync_screen<br/>message loop, pinned.txt"]
    UI["<b>ui/</b><br/>main_window, file_list, sidebar<br/>button, scrollbar, popup_menu, theme"]
    LOADER["<b>app/loader</b><br/>one request slot, latest wins"]
    LAUNCHER["<b>app/launcher</b><br/>one short-lived thread per file opened"]
    MODEL["<b>model/</b><br/>navigator, places, selection, opening<br/>FolderModel, History, sidebar"]
    PLATFORM["<b>platform/</b><br/>WSL distros, known folders, shell_open"]
    FS["<b>fs/</b><br/>directory listing, paths"]
    CORE["<b>core/</b><br/>timer, format"]

    APP <-->|"calls / listener callbacks"| UI
    APP <-->|"request / PostMessage"| LOADER
    APP <-->|"path / PostMessage on failure"| LAUNCHER
    UI -->|"reads"| MODEL
    LOADER --> PLATFORM
    LOADER --> FS
    LAUNCHER --> PLATFORM
    MODEL --> FS
    PLATFORM --> CORE
    FS --> CORE

    classDef uiThread fill:#dbeafe,stroke:#2563eb,color:#111
    classDef loaderThread fill:#fde68a,stroke:#b45309,color:#111
    classDef launcherThread fill:#dcfce7,stroke:#16a34a,color:#111
    classDef shared fill:#f3f4f6,stroke:#6b7280,color:#111
    class APP,UI uiThread
    class LOADER loaderThread
    class LAUNCHER launcherThread
    class MODEL,PLATFORM,FS,CORE shared
```

Blue runs on the **UI thread**, amber on the **loader thread**, green on **launcher threads**
([0007](decisions/0007-opening-files-and-folders.md)), and grey is plain code called
from any of them. For readability the diagram shows only the main dependencies: `app/` also uses `model/` and
`platform/` directly, the loader uses `model/`'s request/result types and `sort_entries`, `ui/` uses `core/` for formatting,
and `tools/bench_list` (`ffm-bench.exe`) uses `fs/` and `core/`. The table lists every allowed
dependency.

| Layer | May use | Holds |
|---|---|---|
| `core/` | nothing | timer, text formatting |
| `fs/` | core | directory listing, path helpers (no window code) |
| `model/` | core, fs | what is shown and the rules for changing it: navigation (`navigator`), pins and WSL distros (`places`), selection and focus (`selection`), what *Open* does (`opening`), entries, history, sidebar items (no window code; unit-tested) |
| `platform/` | core | Windows integration: WSL distros, known folders, opening files with apps (`shell_open`) |
| `ui/` | core, model (read-only) | custom Direct2D controls, theme; draws and handles input |
| `app/` | everything | owns the state, the loader and launcher threads, COM on the UI thread, and the message loop; coordinates `navigator` and `places` and keeps the window in sync ([0009](decisions/0009-split-app-into-model-modules.md)) |

## Opening a folder

Everything that touches the disk happens on the loader thread, so the window never waits for the file
system ([0002](decisions/0002-directory-loading-on-dedicated-worker-thread.md)). Each navigation gets a
new *generation* number; a result whose generation is no longer current is thrown away.

```mermaid
sequenceDiagram
    autonumber
    actor User
    participant MW as ui/main_window
    participant App as app/App (UI thread)
    participant Nav as model/navigator
    participant L as app/loader (loader thread)
    participant FS as fs/dir_list
    participant FL as ui/file_list

    User->>MW: types a path, presses Enter
    MW->>App: on_navigate_typed(text)
    App->>Nav: navigator_go(text)
    Nav-->>App: LoadRequest (normalized path, generation++)
    App->>L: loader_request(request), start 200 ms timer
    Note over L: an older job still running?<br/>CancelSynchronousIo aborts it
    L->>FS: list_directory(path)
    FS-->>L: entries
    L->>L: sort_entries (skipped if superseded)
    L-->>App: PostMessage(WM_APP_LOAD_RESULT, FolderLoad)
    Note over App,MW: the window keeps handling input<br/>and painting the whole time
    App->>Nav: navigator_apply(load)
    Nav-->>App: NavOutcome
    alt Stale
        App->>App: discard (the user navigated elsewhere)
    else Loaded
        Note over Nav: history_commit,<br/>entries swapped into FolderModel
        App->>FL: file_list_model_changed
        FL->>FL: update scrollbar, repaint (Direct2D)
        App->>MW: sync_screen: address, title, back/forward/up, pin state, sidebar highlight, status
    else Failed
        App->>MW: sync_screen: the current folder stays, the error goes in the status line
    end
    opt the timer fires before the result arrives
        App->>Nav: navigator_loading_timeout
        App->>FL: show "Loading…"
    end
```

The same path handles every way of navigating (address bar, double-click, back/forward/up, sidebar).
Clicking a WSL distro's *Home* the first time sends a variant request
([0006](decisions/0006-sidebar-pinned-folders-and-wsl.md)): the loader first reads the distro's
`/etc/passwd` to find the home folder (booting the distro if needed), then lists it. The outcome names
the distro, and the app tells `places` to remember the resolved path for the session.

## Other flows, in brief

| Flow | Path through the code |
|---|---|
| Startup | `app_run`: COM (single-threaded) for the UI thread, load pins, read distros from the registry (no distro is booted), create the main window, start the loader, navigate to the start folder |
| Pin / unpin | ☆ button or right-click → *Unpin* (`popup_menu_show` runs its own modal loop) → `places_toggle_pin` / `places_unpin_item` (sidebar rebuilt) → `pins_save` (temp file, then replace) → `sync_screen` |
| Select | click, Ctrl/Shift+click, keys, typed letters → `ui/file_list` sends a message, never changes the selection → `App` calls `selection_*` → `main_window_selection_changed` repaints and scrolls the focus into view. Up/Back/F5 restore the selection inside `navigator_apply` |
| Open a file | Enter / double-click → `on_activate_row`: a folder navigates; a file → `launcher_open` starts a thread → `shell_open` (`ShellExecuteEx`). Windows reports most failures itself and returns "cancelled"; any other failure comes back as `WM_APP_LAUNCH_FAILED` → status line |
| Right-click → Open | `selection_context_click` (keep the selection if the row is in it) → `plan_open_selection` → our popup menu from a command list → navigate, or one `launcher_open` per file (asks first above 15; folders skipped) |
| Painting | every custom control draws through `D2DSurface` in device-independent pixels with colors from `theme()`; a lost GPU device is recreated on the next paint |
| Scrolling | the list or sidebar owns the scroll position (a `ScrollView`, `ui/scroll_view`); its `scrollbar` child only displays it and requests changes (`WM_SCROLLBAR_SCROLL`) |
| Theme change | Windows broadcasts `WM_SETTINGCHANGE "ImmersiveColorSet"` → `theme_reload` → title bar and every control repaint |
| Shutdown | `WM_DESTROY` → `loader_stop` (cancel, wait up to 500 ms, abandon a thread stuck in a system call) → message loop ends |
