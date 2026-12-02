# 0001. Draw the file list ourselves with Direct2D/DirectWrite

- **Status:** Accepted
- **Date:** 2026-12-02
- **Decided by:** project architect

## Context

The file list in the middle of the window is the core of the app. It must draw rows (icon, name,
size, date modified, type), scroll through 100k+ entries, and support selection (click, Ctrl/Shift+click,
rubber-band, Ctrl+A), keyboard navigation, type-to-find, sortable and resizable columns, inline rename,
drag and drop, DPI scaling and accessibility.

Milestone 1 showed that listing a folder is not the bottleneck (19k entries in about 8 ms). What users
feel as slowness in Explorer is mostly blocking icon/thumbnail loads, expensive sorting, listing on the
UI thread, and shell extensions. So the choice of list control is mainly about **control over
rendering and responsiveness**, and about how far the project can be pushed toward "instant".

## Options considered

### A. Win32 ListView in virtual mode (`LVS_OWNERDATA`)

The control stores no data and asks us only for the rows on screen.

- Selection, keyboard, headers, inline rename, accessibility and DPI come for free.
- Working in about a day; behaves exactly as Windows users expect.
- Limited control over drawing (custom draw only); drawing is GDI-based; smooth pixel scrolling
  and animation are hard. Outgrowing it means replacing it.

### B. Custom list drawn with Direct2D + DirectWrite (chosen)

A blank window where we draw everything on the GPU and handle every input event.

- Full control over drawing, scrolling, caching of text layout, and when work happens.
- The route that leads toward File Pilot–level speed and smooth scrolling.
- We must build selection, keyboard handling, hit-testing, columns, rename and accessibility ourselves.
  Several days to a couple of weeks before it is as solid as A.

### C. A behind our own interface, swap in B later

Ship with ListView hidden behind a small `ui/` interface; write B later behind the same interface if
profiling shows the list is the bottleneck. This was the recommendation during discussion, because it
reaches a working file manager sooner.

## Decision

**Option B.** The file list is a custom control drawn with Direct2D and DirectWrite.
Native Win32 controls remain acceptable for surrounding chrome (address bar, buttons).

## Consequences

- **We own the list's behaviour.** Selection, keyboard navigation, type-to-find, column sort/resize,
  inline rename (including IME text input), hit-testing and scrolling are all our code and our tests.
- **Accessibility is our responsibility.** The list must implement UI Automation providers to be
  usable with screen readers; high contrast and DPI changes must be handled explicitly.
- **All Direct2D drawing happens on the UI thread.** Background threads produce plain data only and
  never draw (see the threading decision, still to be recorded).
- **Milestone 2 takes longer** than it would with ListView; the list needs its own sub-milestones
  (draw and scroll → selection and keyboard → columns → rename → accessibility).
- **Performance work has room to grow:** text layouts can be cached, only changed regions redrawn,
  and rendering profiled directly with the profile build.
- New link dependencies: `d2d1`, `dwrite` (and `ole32` for COM), all part of Windows; no new tools
  to install.
