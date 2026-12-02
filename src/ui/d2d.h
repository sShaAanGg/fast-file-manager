#pragma once
// Direct2D / DirectWrite pieces shared by every custom control (decision 0005).
// UI thread only.

#include <windows.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <stdint.h>

#include <string>

template <class T> void safe_release(T*& p) {
    if (p) { p->Release(); p = nullptr; }
}

// Creates the shared factories once. Safe to call repeatedly; false on failure.
bool d2d_init();

ID2D1Factory* d2d_factory();
IDWriteFactory* dwrite_factory();

// A "Segoe UI" text format. With `one_line`, text doesn't wrap, is vertically centered in
// its rectangle and ends in "…" when too long. The caller owns the result (Release it).
IDWriteTextFormat* d2d_text_format(float size_dip, DWRITE_TEXT_ALIGNMENT align, bool one_line);

// A centered format in the Windows icon font: "Segoe Fluent Icons" (Windows 11), falling back
// to "Segoe MDL2 Assets" (Windows 10). The caller owns the result.
IDWriteTextFormat* d2d_icon_format(float size_dip);

// Glyphs in the Windows icon font.
namespace icon {
constexpr wchar_t kBack     = 0xE72B;
constexpr wchar_t kForward  = 0xE72A;
constexpr wchar_t kUp       = 0xE74A;
constexpr wchar_t kStar     = 0xE734;   // outline
constexpr wchar_t kStarFill = 0xE735;
}

// 0xRRGGBB (the theme's color format) -> Direct2D color.
inline D2D1_COLOR_F d2d_color(uint32_t rgb, float alpha = 1.0f) {
    return D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, alpha);
}

// --- D2DSurface: the per-control drawing state every custom control needs -------------
//
// Typical use in a control's window procedure:
//   WM_NCCREATE                surface_init(s, hwnd)
//   WM_PAINT                   if (surface_begin(s)) { ...draw in DIPs...; surface_end(s); }
//   WM_SIZE                    surface_resize(s)
//   WM_DPICHANGED_AFTERPARENT  surface_dpi_changed(s)
//   WM_NCDESTROY               surface_release(s)

struct D2DSurface {
    HWND hwnd = nullptr;
    ID2D1HwndRenderTarget* rt = nullptr;   // device resources: recreated after GPU device loss
    ID2D1SolidColorBrush* brush = nullptr;
    UINT dpi = 96;
};

void surface_init(D2DSurface& s, HWND hwnd);
// Creates device resources if needed, then BeginDraw with an identity transform.
bool surface_begin(D2DSurface& s);
// EndDraw. If the GPU device was lost, frees the device resources and schedules a repaint.
void surface_end(D2DSurface& s);
void surface_resize(D2DSurface& s);
void surface_dpi_changed(D2DSurface& s);
void surface_release(D2DSurface& s);

inline float surface_dip(const D2DSurface& s, int px) { return px * 96.0f / (float)s.dpi; }
inline int surface_px(const D2DSurface& s, float dip) { return (int)(dip * s.dpi / 96.0f + 0.5f); }
D2D1_SIZE_F surface_size_dip(const D2DSurface& s);   // client size in DIPs

// Drawing helpers (between surface_begin/surface_end).
void surface_fill(D2DSurface& s, D2D1_RECT_F r, uint32_t rgb, float alpha = 1.0f);
void surface_fill_rounded(D2DSurface& s, D2D1_RECT_F r, float radius, uint32_t rgb, float alpha = 1.0f);
void surface_text(D2DSurface& s, const std::wstring& text, IDWriteTextFormat* format, D2D1_RECT_F r,
                  uint32_t rgb, float alpha = 1.0f);
