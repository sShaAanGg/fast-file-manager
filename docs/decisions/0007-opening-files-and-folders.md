# 0007. Open files with their apps on short-lived threads; Open / Open with… menu

- **Status:** Accepted
- **Date:** 2026-12-03
- **Decided by:** project architect

## Context

Double-click or Enter should open a folder in place and a file in its default application, and
right-click should offer a way to choose another application. Opening goes through Windows'
`ShellExecuteEx`, which is usually instant but can block for seconds: files on slow network or WSL
paths, SmartScreen checks, slow-starting handlers, or Windows' own "choose an app" prompt.

The full Explorer right-click menu (*Send to*, archive tools, *Properties*…; "B3" below) is planned
for later and must remain possible.

## Options considered

**A. Which thread launches applications**

- A1. The UI thread: simplest, but the window can freeze during a slow launch.
- **A2. A short-lived thread per launch (chosen).** Never freezes the window; a stuck launch doesn't
  block the next one; errors come back to the UI by message.
- A3. A dedicated launcher thread with a queue (like 0002): full control, but one stuck launch blocks
  all later ones.

**B. What "opening with applications" includes**

- B1. Default application only.
- **B2. Default application, plus right-click → *Open* / *Open with…* (chosen).** *Open with…* shows
  Windows' own "How do you want to open this file?" dialog (`SHOpenWithDialog`).
- B3. B2 plus the full Explorer context menu (COM `IContextMenu`). Deferred; see below.

## Decision

1. **Enter and double-click act on one item only**: the focused item (Enter) or the item clicked
   (double-click), whatever else is selected. A folder opens in place; a file opens in its default
   application.
2. **Opening several items is a context-menu action.** Right-click a selection → *Open* opens every
   selected **file** in its default application; above 15 files it asks for confirmation first, as
   Explorer does. Folders in a multi-item selection are skipped (the status line says how many),
   because navigating into one would replace the folder the selection was made in. If the selection is
   a single folder, *Open* navigates into it.
3. **Each launch runs on its own short-lived thread** created by `app/` (rule 3 of
   [0003](0003-layered-module-layout.md)). The thread initializes COM, calls `ShellExecuteEx` (or
   `SHOpenWithDialog`) with the main window as owner, reports a failure back with `PostMessage`, and
   exits. Paths are copied into the thread; it never touches the model.
4. **Right-click on a file or folder** shows our own popup menu
   ([0004](0004-dark-theme-follow-windows-custom-drawn-controls.md)) with *Open* and, for files,
   *Open with…*.
5. **Windows' dialogs are outside 0004's scope.** The *Open with…* dialog and the error/"choose an
   app" prompts Windows shows are separate system windows, not controls inside ours; they follow the
   system theme themselves.
6. Shell-launching code lives in `platform/shell_open`.

## Compatibility with the full Explorer menu (B3)

B3 is not built now, but this change keeps it possible:

- **Selection yields paths in one folder.** The selection model exposes the selected items as absolute
  paths, always within the current folder: what B3 converts to item IDs (PIDLs) for `IContextMenu`.
- **COM is initialized single-threaded (STA) on the UI thread** at startup, as shell menus require.
- **Menus are built from commands** (`id`, label, enabled, separator), not hard-coded strings, and our
  popup menu supports separators and disabled items, so shell items can later sit beside ours.
- **Code placement:** B3's code would sit beside `platform/shell_open` as `platform/shell_menu`, and the
  main window would forward menu messages (`WM_INITMENUPOPUP`, `WM_DRAWITEM`, `WM_MEASUREITEM`,
  `WM_MENUCHAR`) to it while the shell menu is open.

Two questions are left for B3's own decision record:

- **Dark mode.** `IContextMenu` fills a native Windows menu whose extension items draw themselves and
  fill submenus lazily, so it can't be redrawn in our style. Likely approach: our menu with a final
  *Show more options* entry that opens the native menu (light in dark mode, as Windows 11's own
  Explorer does), unless 0004 is revisited.
- **Threading (deliberately left open).** COM requires a shell menu and its extensions to run on the
  thread that created it, with a message loop. Two options were weighed and the choice is deferred to
  when B3 is built:
  - *a. On the UI thread, as Explorer does.* Simple and standard, but a misbehaving extension can
    freeze the window while one of its commands runs.
  - *b. A dedicated shell-menu thread* with its own message loop and hidden window, receiving the
    selected paths. The main window never freezes because of an extension, at the cost of cross-thread
    window ownership, focus and activation, a second COM apartment, and passing selection and results
    between threads.

  The architect's inclination is **b** (the same preference for control as in
  [0002](0002-directory-loading-on-dedicated-worker-thread.md)); deferring keeps today's work from
  depending on either. Nothing in this change prevents b: the UI thread's COM setup, the paths-based
  selection and the command-list menus work the same whichever thread ends up owning the shell menu.

## Consequences

- Opening never blocks the window, at the cost of one thread per launch (fine for user-driven actions).
- Launch failures appear in the status line; Windows may additionally show its own dialog.
- `popup_menu` gains separators and disabled items; right-click menus are assembled from command lists.
- The UI thread initializes COM at startup.
