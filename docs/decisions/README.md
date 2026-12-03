# Architecture decisions

Each significant design decision is recorded as one short, numbered file: what problem we faced,
which options we considered, what we chose, and what that commits us to. Records are never deleted;
if a decision is reversed, a new record supersedes the old one and the old one's status says so.

| #    | Decision | Status |
|------|----------|--------|
| [0001](0001-custom-direct2d-file-list.md) | Draw the file list ourselves with Direct2D/DirectWrite | Accepted |
| [0002](0002-directory-loading-on-dedicated-worker-thread.md) | List folders on a dedicated worker thread, deliver results in one message | Accepted |
| [0003](0003-layered-module-layout.md) | Organize the code in layers with one-way dependencies | Accepted |
| [0004](0004-dark-theme-follow-windows-custom-drawn-controls.md) | Follow the Windows app theme; draw every control ourselves | Accepted |
| [0005](0005-custom-controls-as-child-windows.md) | Build custom controls as one child window each | Accepted |
| [0006](0006-sidebar-pinned-folders-and-wsl.md) | Sidebar with pinned folders and WSL distros | Accepted |
| [0007](0007-opening-files-and-folders.md) | Open files with their apps on short-lived threads; Open / Open with… menu | Accepted |
| [0008](0008-tests.md) | Unit tests as a third program; GUI test scripts in the repo | Accepted |
| [0009](0009-split-app-into-model-modules.md) | Split `app.cpp`: navigation and places as pure `model/` modules that return outcomes | Accepted |
| [0010](0010-registered-apps-and-settings-page.md) | Let users register apps for *Open with ▸*, on a settings page inside the main window | Accepted |

## Format

```markdown
# NNNN. Title in the imperative

- **Status:** Proposed | Accepted | Superseded by NNNN
- **Date:** YYYY-MM-DD
- **Decided by:** ...

## Context
## Options considered
## Decision
## Consequences
```
