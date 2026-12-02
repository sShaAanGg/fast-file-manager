#pragma once
// Direct2D / DirectWrite objects shared by every custom control (decision 0005).
// UI thread only.

#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <stdint.h>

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

// 0xRRGGBB (the theme's color format) -> Direct2D color.
inline D2D1_COLOR_F d2d_color(uint32_t rgb, float alpha = 1.0f) {
    return D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, alpha);
}
