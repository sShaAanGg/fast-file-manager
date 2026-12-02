#pragma once
// High-resolution wall-clock timer (QueryPerformanceCounter).

#include <windows.h>
#include <stdint.h>

static inline int64_t timer_now(void) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

static inline double timer_ms_since(int64_t start) {
    static int64_t freq = 0;
    if (!freq) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        freq = f.QuadPart;
    }
    return (double)(timer_now() - start) * 1000.0 / (double)freq;
}
