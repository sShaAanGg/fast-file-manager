# 0004. Follow the Windows app theme; draw every control ourselves

- **Status:** Accepted
- **Date:** 2026-12-02
- **Decided by:** project architect

## Context

The app needs a dark theme. The custom Direct2D list ([0001](0001-custom-direct2d-file-list.md))
can use any colors, but the window also contains Windows-provided pieces: the title bar, push buttons,
the address-bar edit box, scrollbars and (soon) popup menus. With documented APIs alone, only the
title bar can be made dark; the rest stay light in a dark window.

## Options considered

**How the theme is chosen**

- **A. Follow the Windows "app mode" setting automatically, switching live when it changes (chosen).**
- B. A manual toggle saved in settings.
- C. Follow Windows, with a manual override (can be added on top of A later).

**How Windows-provided controls go dark**

- i. Documented APIs only: dark title bar, everything else stays light.
- ii. Windows' built-in dark control themes (`DarkMode_Explorer` etc.) enabled through undocumented,
  ordinal-only `uxtheme.dll` functions: complete and cheap, but relies on undocumented behaviour.
- **iii. Replace the Windows-provided controls with our own Direct2D controls (chosen).**

## Decision

1. The app follows the Windows app theme (light or dark). It re-reads the setting when Windows
   broadcasts `WM_SETTINGCHANGE` with `"ImmersiveColorSet"` and repaints, without a restart.
2. **Every control inside the window is drawn by us**: buttons, scrollbars, the sidebar, popup menus
   and, eventually, the address-bar text box. No undocumented APIs are used.
3. The **title bar** is the exception: it is made dark with the documented DWM attribute
   `DWMWA_USE_IMMERSIVE_DARK_MODE`. Drawing our own title bar (custom frame, snap layouts, resize
   borders) is out of scope.
4. **High contrast** overrides the theme: when a high-contrast scheme is active, all controls use the
   system colors (`GetSysColor`) instead of our palette.
5. All colors come from one theme module (`ui/theme`), so no control hard-codes a color.

## Consequences

- **We build and own a small control set:** button, scrollbar, popup menu, sidebar, and a text box.
  Each needs its own keyboard handling, focus visuals and UI Automation support.
- **The text box is the largest piece:** caret, selection, clipboard, undo, word navigation and IME
  composition (e.g. Chinese input). Until it exists, the native edit box stays, colored through the
  documented `WM_CTLCOLOREDIT` message; its border and caret may not fully match the theme.
- **The current native scrollbar in the file list is replaced** by our own.
- **The setting is read from the registry** (`HKCU\...\Themes\Personalize\AppsUseLightTheme`). It is
  the value every Win32 app uses, though not a formally documented API; if it's missing, the app
  defaults to light.
- **Visual consistency is entirely ours:** hover, pressed, focus and disabled states must be designed
  for both themes.
