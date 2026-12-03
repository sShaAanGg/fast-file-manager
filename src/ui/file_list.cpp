#include "ui/file_list.h"

#include <windowsx.h>

#include <algorithm>
#include <string>

#include "core/format.h"
#include "ui/control.h"
#include "ui/d2d.h"
#include "ui/scroll_view.h"
#include "ui/scrollbar.h"
#include "ui/theme.h"

namespace {

const wchar_t kClassName[] = L"FfmFileList";

// Layout in DIPs (device-independent pixels, 1/96 inch). Direct2D scales them to the
// monitor's DPI because the render target's DPI is set to the window's DPI.
constexpr float kHeaderH = 26.0f;
constexpr float kRowH    = 24.0f;
constexpr float kPadX    = 10.0f;
constexpr float kIcon    = 16.0f;
constexpr float kIconGap = 8.0f;
constexpr float kColGap  = 16.0f;
constexpr float kDateW   = 150.0f;
constexpr float kSizeW   = 90.0f;
constexpr float kFontDip = 12.0f;   // 9 pt

// Text formats shared by all lists, created once (factories live in ui/d2d).
struct Shared {
    IDWriteTextFormat* text = nullptr;     // left-aligned, one line, "…" when too long
    IDWriteTextFormat* right = nullptr;    // same, right-aligned (size column)
    IDWriteTextFormat* message = nullptr;  // centered, wrapping ("Loading…", errors)
} g;

struct FileList {
    D2DSurface surface;
    ScrollView scroll;          // the rows scroll under the fixed header; our own scrollbar (0004)
    const FolderModel* model = nullptr;
    HoverItem hover;            // row under the mouse
    bool focus_visible = false; // draw the focus rectangle: only after keyboard use, like Windows
};

FileList* from_hwnd(HWND hwnd) { return control_state<FileList>(hwnd); }

bool init_shared() {
    if (g.text) return true;
    if (!d2d_init()) return false;
    g.text    = d2d_text_format(kFontDip, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    g.right   = d2d_text_format(kFontDip, DWRITE_TEXT_ALIGNMENT_TRAILING, true);
    g.message = d2d_text_format(kFontDip, DWRITE_TEXT_ALIGNMENT_CENTER, false);
    return g.text && g.right && g.message;
}

// --- Geometry --------------------------------------------------------------------

int view_height(const FileList* fl) {   // visible height of the rows area, DIPs
    return std::max(0, (int)(surface_size_dip(fl->surface).height - kHeaderH));
}

bool rows_visible(const FileList* fl) {
    return fl->model && fl->model->state == FolderState::Loaded && !fl->model->show_loading;
}

int row_count(const FileList* fl) { return rows_visible(fl) ? (int)fl->model->entries.size() : 0; }

int content_height(const FileList* fl) { return row_count(fl) * (int)kRowH; }

// Width available to the columns: the scrollbar's strip is reserved only while it's shown.
float content_width(const FileList* fl) {
    float w = surface_size_dip(fl->surface).width;
    return scroll_view_needed(fl->scroll) ? w - kScrollbarWidthDip : w;
}

// Row under a client-area point (pixels), or -1.
int hit_test(const FileList* fl, int x_px, int y_px) {
    float x = surface_dip(fl->surface, x_px), y = surface_dip(fl->surface, y_px);
    if (y < kHeaderH || x >= content_width(fl)) return -1;
    int row = (int)((y - kHeaderH + fl->scroll.pos) / kRowH);
    return (row >= 0 && row < row_count(fl)) ? row : -1;
}

struct Columns {
    float icon_x, name_x, name_r, date_x, date_r, size_x, size_r;
};

Columns columns(float width) {
    Columns c;
    c.size_r = width - kPadX;
    c.size_x = c.size_r - kSizeW;
    c.date_r = c.size_x - kColGap;
    c.date_x = c.date_r - kDateW;
    c.icon_x = kPadX;
    c.name_x = c.icon_x + kIcon + kIconGap;
    c.name_r = c.date_x - kColGap;
    return c;
}

// --- Scrolling -------------------------------------------------------------------

// The rows, the model or the window size changed: re-measure and keep the scrollbar in step.
void layout(FileList* fl) {
    scroll_view_layout(fl->scroll, fl->surface, content_height(fl), view_height(fl), kHeaderH);
}

// Scrolls as little as possible so `row` is fully visible, or with `center`, puts it in the
// middle of the view (used when arriving in a folder). Returns true if the view scrolled.
bool reveal_row(FileList* fl, int row, bool center) {
    if (row < 0 || row >= row_count(fl)) return false;
    const int top = row * (int)kRowH, bottom = top + (int)kRowH, page = fl->scroll.page;
    if (top >= fl->scroll.pos && bottom <= fl->scroll.pos + page) return false;
    if (center) return scroll_view_scroll_to(fl->scroll, top - (page - (int)kRowH) / 2);
    return scroll_view_scroll_to(fl->scroll, top < fl->scroll.pos ? top : bottom - page);
}

// Keys that move the focus, or false for any other key.
bool nav_key(WPARAM vk, NavKey& key) {
    switch (vk) {
    case VK_UP:    key = NavKey::Up; return true;
    case VK_DOWN:  key = NavKey::Down; return true;
    case VK_PRIOR: key = NavKey::PageUp; return true;
    case VK_NEXT:  key = NavKey::PageDown; return true;
    case VK_HOME:  key = NavKey::Home; return true;
    case VK_END:   key = NavKey::End; return true;
    }
    return false;
}

LPARAM key_flags() {
    return (GetKeyState(VK_CONTROL) < 0 ? MK_CONTROL : 0) | (GetKeyState(VK_SHIFT) < 0 ? MK_SHIFT : 0);
}

// --- Drawing ---------------------------------------------------------------------

void draw_icon(D2DSurface& s, float x, float yc, bool dir, float alpha) {
    const Palette& t = theme();
    if (dir) {   // folder: a tab plus a body
        surface_fill_rounded(s, D2D1::RectF(x, yc - 7, x + 7, yc - 3), 1, t.folder_tab, alpha);
        surface_fill_rounded(s, D2D1::RectF(x, yc - 5, x + kIcon, yc + 6), 1.5f, t.folder, alpha);
    } else {     // file: a page with an outline
        D2D1_ROUNDED_RECT page = D2D1::RoundedRect(D2D1::RectF(x + 2.5f, yc - 7.5f, x + 13.5f, yc + 7.5f), 1, 1);
        s.brush->SetColor(d2d_color(t.file_fill, alpha));
        s.rt->FillRoundedRectangle(page, s.brush);
        s.brush->SetColor(d2d_color(t.file_outline, alpha));
        s.rt->DrawRoundedRectangle(page, s.brush, 1.0f);
    }
}

void draw_message(D2DSurface& s, const std::wstring& text, float width) {
    surface_text(s, text, g.message, D2D1::RectF(kPadX, kHeaderH + 24, width - kPadX, kHeaderH + 200), theme().text_dim);
}

void paint(FileList* fl) {
    D2DSurface& s = fl->surface;
    if (!surface_begin(s)) return;
    const Palette& t = theme();
    s.rt->Clear(d2d_color(t.window_bg));

    const D2D1_SIZE_F size = surface_size_dip(s);
    const float width = content_width(fl);
    const Columns col = columns(width);

    // Header (fixed; doesn't scroll).
    surface_text(s, L"Name", g.text, D2D1::RectF(col.icon_x, 0, col.name_r, kHeaderH), t.text_dim);
    surface_text(s, L"Date modified", g.text, D2D1::RectF(col.date_x, 0, col.date_r, kHeaderH), t.text_dim);
    surface_text(s, L"Size", g.right, D2D1::RectF(col.size_x, 0, col.size_r, kHeaderH), t.text_dim);
    surface_fill(s, D2D1::RectF(0, kHeaderH - 1, size.width, kHeaderH), t.separator);

    s.rt->PushAxisAlignedClip(D2D1::RectF(0, kHeaderH, width, size.height), D2D1_ANTIALIAS_MODE_ALIASED);
    const FolderModel* m = fl->model;
    if (m && m->show_loading) {
        draw_message(s, L"Loading…", width);
    } else if (m && m->state == FolderState::Error) {
        draw_message(s, L"Can't open “" + m->error_path + L"”\n\n" + format_win32_error(m->error) +
                            L" (" + std::to_wstring(m->error) + L")", width);
    } else if (m && m->state == FolderState::Loaded && m->entries.empty()) {
        draw_message(s, L"This folder is empty.", width);
    } else if (rows_visible(fl)) {
        const int n = (int)m->entries.size();
        const bool focused = fl->focus_visible && GetFocus() == s.hwnd;
        int first = fl->scroll.pos / (int)kRowH;
        float y = kHeaderH + first * kRowH - (float)fl->scroll.pos;
        for (int i = first; i < n && y < size.height; i++, y += kRowH) {
            const FileEntry& e = m->entries[i];
            const bool dir = entry_is_dir(e);
            const bool hidden = (e.attrs & FILE_ATTRIBUTE_HIDDEN) != 0;
            const bool hovered = i == fl->hover.index;
            const bool selected = selection_is_selected(m->selection, (size_t)i);

            const D2D1_RECT_F row = D2D1::RectF(0, y, width, y + kRowH);
            if (selected) surface_fill(s, row, hovered ? t.select_hover_bg : t.select_bg);
            else if (hovered) surface_fill(s, row, t.hover_bg);
            if (focused && i == m->selection.focus) {   // inset so the whole outline stays visible
                s.brush->SetColor(d2d_color(t.focus_ring));
                s.rt->DrawRectangle(D2D1::RectF(row.left + 1.5f, row.top + 0.5f, row.right - 1.5f, row.bottom - 0.5f),
                                    s.brush, 1.0f);
            }
            draw_icon(s, col.icon_x, y + kRowH / 2, dir, hidden ? 0.5f : 1.0f);

            // High contrast puts text on a highlight background in the highlight-text color;
            // elsewhere select_text == hover_text == text.
            const bool lit = selected || hovered;
            const uint32_t lit_text = selected ? t.select_text : t.hover_text;
            const uint32_t name_color = lit ? lit_text : (hidden ? t.text_dim : t.text);
            const uint32_t info_color = lit && t.high_contrast ? lit_text : t.text_dim;
            surface_text(s, e.name, g.text, D2D1::RectF(col.name_x, y, col.name_r, y + kRowH), name_color);
            surface_text(s, format_filetime(e.mtime), g.text, D2D1::RectF(col.date_x, y, col.date_r, y + kRowH), info_color);
            if (!dir)
                surface_text(s, format_size_kb(e.size), g.right, D2D1::RectF(col.size_x, y, col.size_r, y + kRowH), info_color);
        }
    }
    s.rt->PopAxisAlignedClip();
    surface_end(s);
}

// --- Window procedure -------------------------------------------------------------

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    FileList* fl = from_hwnd(hwnd);
    switch (msg) {
    case WM_NCCREATE:
        control_create_state<FileList>(hwnd);
        break;
    case WM_CREATE:
        return scroll_view_init(fl->scroll, hwnd, ((CREATESTRUCTW*)lp)->hInstance) ? 0 : -1;
    case WM_NCDESTROY:
        control_destroy_state(hwnd, fl);
        break;

    case WM_ERASEBKGND:
        return 1;   // we paint every pixel; skipping the erase avoids flicker
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        paint(fl);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
    case WM_DPICHANGED_AFTERPARENT:
        control_surface_changed(fl->surface, msg);
        layout(fl);
        return 0;

    case WM_SCROLLBAR_SCROLL:
        if (scroll_view_scroll_to(fl->scroll, (int)wp)) InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL:
        if (scroll_view_wheel(fl->scroll, wp, (int)kRowH)) InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_MOUSEMOVE:
        if (hover_item_move(fl->hover, hwnd, hit_test(fl, GET_X_LPARAM(lp), GET_Y_LPARAM(lp))))
            InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_MOUSELEAVE:
        if (hover_item_leave(fl->hover)) InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        SetFocus(hwnd);
        fl->focus_visible = false;
        const int row = hit_test(fl, GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        SendMessageW(GetParent(hwnd), WM_FILELIST_CLICK, (WPARAM)(INT_PTR)row, (LPARAM)(wp & (MK_CONTROL | MK_SHIFT)));
        return 0;
    }
    case WM_KEYDOWN:
        // Ctrl or Shift alone (held for a Ctrl/Shift+click, auto-repeating) isn't keyboard navigation.
        if (!fl->focus_visible && wp != VK_CONTROL && wp != VK_SHIFT) {
            fl->focus_visible = true;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        if (wp == 'A' && GetKeyState(VK_CONTROL) < 0) {
            SendMessageW(GetParent(hwnd), WM_FILELIST_SELECT_ALL, 0, 0);
            return 0;
        }
        if (row_count(fl) > 0) {
            NavKey key;
            const int focus = fl->model->selection.focus;
            if (nav_key(wp, key)) {
                const int page_rows = std::max(1, view_height(fl) / (int)kRowH);
                const int row = selection_key_target(focus, (size_t)row_count(fl), key, page_rows);
                SendMessageW(GetParent(hwnd), WM_FILELIST_MOVE, (WPARAM)row, key_flags());
                return 0;
            }
            if (wp == VK_SPACE) {
                SendMessageW(GetParent(hwnd), WM_FILELIST_SPACE, GetKeyState(VK_CONTROL) < 0, 0);
                return 0;
            }
            if (wp == VK_RETURN && focus >= 0) {
                SendMessageW(GetParent(hwnd), WM_FILELIST_ACTIVATE, (WPARAM)focus, 0);
                return 0;
            }
        }
        break;
    case WM_CHAR:   // type-to-find; control characters (Ctrl+A, Enter...) and Space are keys, above
        if (wp > L' ' && wp != 0x7F && GetKeyState(VK_CONTROL) >= 0)
            SendMessageW(GetParent(hwnd), WM_FILELIST_TYPE, wp, (LPARAM)GetMessageTime());
        return 0;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(hwnd, nullptr, FALSE);   // the focus rectangle comes and goes
        return 0;
    case WM_RBUTTONDOWN:
        SetFocus(hwnd);
        fl->focus_visible = false;
        return 0;
    case WM_CONTEXTMENU: {   // after a right-click (DefWindowProc sends it), or the menu key: lParam -1
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int row;
        if (lp == -1) {
            row = fl->model && rows_visible(fl) ? fl->model->selection.focus : -1;
            if (row < 0) return 0;
            reveal_row(fl, row, false);
            pt.x = surface_px(fl->surface, 40.0f);
            pt.y = surface_px(fl->surface, kHeaderH + (row + 1) * kRowH - (float)fl->scroll.pos);
            ClientToScreen(hwnd, &pt);
        } else {
            POINT client = pt;
            ScreenToClient(hwnd, &client);
            row = hit_test(fl, client.x, client.y);
        }
        SendMessageW(GetParent(hwnd), WM_FILELIST_CONTEXT, (WPARAM)(INT_PTR)row, MAKELPARAM(pt.x, pt.y));
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        int row = hit_test(fl, GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (row >= 0) SendMessageW(GetParent(hwnd), WM_FILELIST_ACTIVATE, (WPARAM)row, 0);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

HWND file_list_create(HWND parent, HINSTANCE inst, int control_id) {
    if (!init_shared()) return nullptr;
    // CS_DBLCLKS: deliver WM_LBUTTONDBLCLK.
    if (!control_register_class(inst, kClassName, wnd_proc, CS_DBLCLKS)) return nullptr;
    // WS_CLIPCHILDREN: our drawing must not cover the scrollbar child.
    return CreateWindowExW(0, kClassName, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPCHILDREN,
                           0, 0, 0, 0, parent, (HMENU)(INT_PTR)control_id, inst, nullptr);
}

void file_list_set_model(HWND list, const FolderModel* model) {
    if (FileList* fl = from_hwnd(list)) {
        fl->model = model;
        file_list_model_changed(list, true);
    }
}

void file_list_model_changed(HWND list, bool reset_scroll) {
    FileList* fl = from_hwnd(list);
    if (!fl) return;
    if (reset_scroll) fl->scroll.pos = 0;
    hover_item_reset(fl->hover);
    layout(fl);
    if (reset_scroll && fl->model) reveal_row(fl, fl->model->selection.focus, true);
    InvalidateRect(list, nullptr, FALSE);
}

void file_list_show_focus(HWND list) {
    if (FileList* fl = from_hwnd(list)) {
        fl->focus_visible = true;
        InvalidateRect(list, nullptr, FALSE);
    }
}

void file_list_selection_changed(HWND list, bool reveal_focus) {
    FileList* fl = from_hwnd(list);
    if (!fl) return;
    if (reveal_focus && fl->model) reveal_row(fl, fl->model->selection.focus, false);
    InvalidateRect(list, nullptr, FALSE);
}
