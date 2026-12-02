# Architecture decisions

Each significant design decision is recorded as one short, numbered file: what problem we faced,
which options we considered, what we chose, and what that commits us to. Records are never deleted;
if a decision is reversed, a new record supersedes the old one and the old one's status says so.

| #    | Decision | Status |
|------|----------|--------|
| [0001](0001-custom-direct2d-file-list.md) | Draw the file list ourselves with Direct2D/DirectWrite | Accepted |
| [0002](0002-directory-loading-on-dedicated-worker-thread.md) | List folders on a dedicated worker thread, deliver results in one message | Accepted |
| [0003](0003-layered-module-layout.md) | Organize the code in layers with one-way dependencies | Accepted |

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
