# 0005. Build custom controls as one child window each

- **Status:** Accepted
- **Date:** 2026-12-02
- **Decided by:** project architect

## Context

[0004](0004-dark-theme-follow-windows-custom-drawn-controls.md) commits us to drawing every control
ourselves (buttons, scrollbar, sidebar, popup menu, text box, file list). That raises a structural
question: is each control its own window, or is the whole window one drawing surface with our own
layout and input routing?

## Options considered

- **C1. One child window (`HWND`) per control, each with its own Direct2D render target (chosen).**
  Windows keeps routing keyboard focus, Tab order, mouse capture and IME placement; each control is
  self-contained and exposes its own UI Automation tree; the existing `file_list` keeps working as is.
  Costs: several render targets; overlays that cross controls need popup windows; resizing repaints
  controls separately.
- C2. One surface for the whole window (the File Pilot model). One draw per frame, seamless resizing
  and in-window overlays, but we would reimplement focus, Tab order, capture, hit-testing, IME
  placement and a single hand-built UI Automation tree, and rewrite `file_list`. Weeks of
  infrastructure before a visible feature.
- (Native TreeView / owner-drawn ListBox for the sidebar were excluded by 0004: their scrollbars and
  glyphs can't follow the dark theme without undocumented APIs.)

Rendering speed is the same for both: per-frame cost is dominated by text layout of the visible rows.
C2's advantage is smoothness of resizing and animation, not how fast folders appear.

## Decision

1. **Every custom control is a child window** with its own window class, its own Direct2D render
   target, and its own `ui/<control>.{h,cpp}` module, following the pattern of `ui/file_list`.
2. **Shared Direct2D/DirectWrite setup lives in one helper** (`ui/d2d`): the factories, text formats
   and the theme palette lookup, used by every control.
3. Controls **report to their parent** with window messages (as `WM_FILELIST_ACTIVATE` does) and
   never call into `app/`. The main window translates them into `MainWindowListener` calls.
4. **Popups** (menus, later tooltips) are top-level popup windows owned by the main window.

## Consequences

- The structure built in Milestone 2.1 stays; new controls are added one module at a time.
- Each control must handle its own keyboard input, focus drawing, DPI changes
  (`WM_DPICHANGED_AFTERPARENT`), theme changes and device loss, so these patterns should be shared
  through `ui/d2d` rather than copied.
- If seams during window resizing ever become a problem, moving to C2 is a contained refactor:
  each control already draws itself.
