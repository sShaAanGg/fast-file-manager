#pragma once
// Application wiring: owns the model, history and loader thread, and runs the
// message loop (decision 0003: app/ depends on everything, nothing depends on app/).

#include <windows.h>

int app_run(HINSTANCE inst, int show);
