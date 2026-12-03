# 0010. Let users register apps for *Open with ▸*, on a settings page inside the main window

- **Status:** Accepted
- **Date:** 2026-12-03
- **Decided by:** project architect

## Context

[0007](0007-opening-files-and-folders.md) gives files *Open with…*, which shows Windows' own "How do
you want to open this file?" dialog (`SHOpenWithDialog`). Folders need the same: for example opening a
folder as an IntelliJ project, or in another terminal or file manager. But Windows has no *Open with*
for folders. Tested on 2026-12-03: `SHOpenWithDialog` on a folder returns `S_OK` immediately, and the
`OpenWith.exe` it starts exits without showing anything. Explorer doesn't offer it either.

Three ways were weighed:

- **A.** Build *Open with ▸* from the commands apps register for folders in the registry
  (`HKCR\Directory\shell`: what Explorer's own folder menu shows).
- **B. Let users register the apps themselves, on a settings page (chosen).**
- **C.** Build the full Explorer context menu now (0007's deferred "B3").

B was chosen: the user decides exactly which apps appear, under the names they want, with the
arguments each app needs. It doesn't depend on how, or whether, an app registers itself with
Explorer, and it introduces the settings page that later settings will need. A and C stay possible
later; nothing here prevents either.

## Decisions

### 1. The settings page is a page inside the main window

| Option | For | Against |
|---|---|---|
| **1a. A page inside the main window (chosen)**: ☰ swaps the sidebar and the file list for the page; ← or Esc goes back | One window: the theme, DPI, title bar and focus handling already in place still apply; reuses our controls; the folder stays loaded underneath; nothing new can open behind the main window | No browsing while the page is open (settings are rarely changed) |
| 1b. A separate settings window, as IntelliJ does | Browse while it's open | A second top-level window: its own dark title bar, DPI, staying on top, focus between windows, probably blocking the main window: new code paths |

The main window shows one *view* at a time: **browse** (sidebar + list) or **settings**. The toolbar,
address bar and status line stay; while the settings page is shown, the address bar, Back/Forward/Up
and ☆ are disabled.

### 2. What a registered app holds

- **Name**, shown in the menu. Filled in from the program's description (version information) when
  added; editable.
- **Program**: the absolute path of an `.exe`.
- **Arguments**, with `%1` standing for the path being opened (quoted as needed by the user). The
  default is `"%1"`, which suits IntelliJ, VS Code and File Pilot; Pebrel, for example, needs
  `--working-directory "%1"`. If `%1` is missing, the quoted path is appended.

### 3. Where registered apps appear: an *Open with ▸* submenu, for folders and files

Right-click on a single item shows *Open with ▸*, a submenu:

- the registered apps, in the order of the settings page;
- for a file: a separator, then *Choose another app…*, which is 0007's Windows dialog;
- always: a separator, then *Manage apps…*, which opens the settings page.

With no registered apps, the submenu shows only those last entries. With several items selected,
*Open with ▸* is not shown (as before). This replaces 0007's top-level *Open with…* item for files.
Our popup menu gains **submenus**, still built from command lists (0007).

### 4. The settings page: a list of apps, with Add, Edit and Remove

- **Add…** opens Windows' standard file picker (`IFileOpenDialog`), filtered to programs (`*.exe`).
  Like 0007's *Open with* dialog, it is a separate Windows dialog, outside the scope of
  [0004](0004-dark-theme-follow-windows-custom-drawn-controls.md).
- Choosing an app in the list shows its **name** and **arguments** in two edit boxes below, plus its
  program path. Changes are saved when the box loses focus or Enter is pressed. **Remove** deletes the
  selected app; **Move up / Move down** set the menu order.
- Until our own text box exists (the parked part of 0004), the edit boxes are the same themed native
  edit control as the address bar.
- Keyboard: Tab cycles through the page's controls; Esc or the ← button goes back to browsing.

### 5. Storage: `apps.txt` beside `pinned.txt`

`%APPDATA%\ffm\apps.txt` (or `FFM_CONFIG_DIR`), in the style of `pinned.txt`
([0006](0006-sidebar-pinned-folders-and-wsl.md)): UTF-8, one app per line, fields separated by tabs
(`name`, `program`, `arguments`), saved through a temporary file that then replaces the old one. A
missing file means no apps. Parsing and formatting are in `model/` (unit-tested); reading and writing
the file in `app/`. One shared settings file can wait until there is a second setting.

### 6. The ☰ button opens the settings page directly

An icon button left of ←, with the Segoe Fluent "GlobalNavigationButton" glyph (three lines, as in
IntelliJ and File Pilot). It opens the settings page; it doesn't open a main menu. Clicking it again,
or ← / Esc, goes back.

### 7. Running a registered app: `CreateProcess` on a launcher thread

The command line is the quoted program path plus the arguments with `%1` replaced. It starts on a
short-lived launcher thread as in 0007, in the opened folder (for a file, its folder). Windows shows
nothing when `CreateProcess` fails (e.g. the program was uninstalled), so failures go to the status
line, naming the app.

## Code placement

| Code | Layer | Contents |
|---|---|---|
| `model/apps` | model | `RegisteredApp`, parse/format `apps.txt`, the command line for a path (`%1`), add/remove/move |
| `app/apps_file` | app | read/write `apps.txt` (like `app/pins_file`) |
| `app/launcher` | app | gains `launcher_run(app, path)`: `CreateProcess` on its own thread |
| `platform/shell_open` | platform | gains `exe_description(path)` (version information) and `pick_program(owner)` (`IFileOpenDialog`) |
| `ui/settings_page` | ui | the page: a list of apps (our Direct2D list), buttons, two edit boxes; reads `model/apps`, reports actions to the app |
| `ui/popup_menu` | ui | submenus |
| `ui/main_window` | ui | the ☰ button, and switching between the browse and settings views |

## Consequences

- Folders and files both get *Open with ▸*, with apps the user chose; files keep Windows' own chooser.
- The main window gains a second view, which later settings can share.
- Two more Windows dialogs (the file picker, and 0007's) appear in the system theme, not ours.
- A registered app is a plain command line: it can't express apps that only work through shell
  verbs or COM. Option A or C could add those later.
