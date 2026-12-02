# 0006. Sidebar with pinned folders and WSL distros

- **Status:** Accepted
- **Date:** 2026-12-02
- **Decided by:** project architect

## Context

The window needs a navigation sidebar: folders the user pins, and quick access to WSL distributions
(a core goal of the project). WSL folders are reached through `\\wsl.localhost\<distro>\...`;
touching such a path **boots the distro** if it isn't running (1–5 s).

Measured on the development machine: reading the installed distros from the registry
(`HKCU\Software\Microsoft\Windows\CurrentVersion\Lxss`) is instant; running `wsl.exe -l -q` took
187 ms and spawns a process.

## Options considered

- **WSL section:** (A) one entry per distro root; **(B) roots plus each distro's home folder, with
  the home folder found lazily when first clicked (chosen)**; (C) no automatic entries, pin manually.
- **Default pins:** **Explorer's defaults (chosen)** vs an empty list.
- **Pin / unpin:** **a ☆/★ toggle next to the address bar plus right-click → Unpin (chosen)**.
- **Storage:** **plain UTF-8 text file (chosen)** vs registry vs JSON.
- **Shape:** **flat list with section headings (chosen)** vs an Explorer-style tree.
- **Drawing:** custom Direct2D child window, per [0005](0005-custom-controls-as-child-windows.md).

## Decision

1. **Layout:** a fixed-width sidebar (about 200 DIP) to the left of the file list, drawn by a new
   `ui/sidebar` control. Flat, with two section headings:
   - **Pinned:** the user's pinned folders, in order.
   - **WSL:** for each installed distro, two entries: its root (`\\wsl.localhost\Ubuntu`) and its
     home folder.
2. **Distros come from the registry** (`Lxss` subkeys: `DistributionName`, `DefaultUid`), read at
   startup and when the sidebar is refreshed. **Nothing at startup touches `\\wsl.localhost`**, so no
   distro is booted just by opening the app.
3. **Home folders are resolved lazily:** the first click on a distro's home entry reads
   `\\wsl.localhost\<distro>\etc\passwd` (which boots the distro if needed), finds the line for
   `DefaultUid`, and navigates to its home directory. This runs **on the loader thread** as part of
   that navigation request, so the window stays responsive and shows "Loading…" during the boot. The
   resolved path is cached for the session.
4. **First run:** if no pins file exists, Pinned starts with Desktop, Downloads, Documents, Pictures
   and the user folder, resolved with `SHGetKnownFolderPath` so OneDrive redirection is respected.
5. **Pinning:** a ☆/★ toggle button next to the address bar pins or unpins the current folder;
   right-clicking a pinned entry opens our own popup menu with *Unpin*. Reordering comes later.
6. **Storage:** `%APPDATA%\ffm\pinned.txt`, UTF-8, one path per line, in display order. Written when
   the pins change; a missing or unreadable file falls back to the defaults.
7. **Code placement** (per [0003](0003-layered-module-layout.md)):
   - `model/sidebar`: sections and items, pin/unpin logic (no window code);
   - `platform/known_folders`, `platform/wsl`: Windows known folders, the WSL registry key and the
     `/etc/passwd` lookup;
   - `app/`: loads and saves `pinned.txt`, wires sidebar clicks to navigation.

## Consequences

- The **first code in `platform/`** is created.
- The loader request gains a second kind ("resolve WSL home, then list"), still on the single
  dedicated thread of [0002](0002-directory-loading-on-dedicated-worker-thread.md).
- The sidebar needs the same keyboard support as the list; Milestone 2.2 covers both.
- Distros installed or removed while the app runs appear after a sidebar refresh (F5 or restart),
  not instantly.
- A tree view (expanding folders in place) is not ruled out, but would need per-node lazy loading and
  care not to boot distros by expanding them.
