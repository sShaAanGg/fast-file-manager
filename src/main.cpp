// ffm.exe entry point (GUI). Usage: ffm.exe [folder]
#include <windows.h>

#include "app/app.h"

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    return app_run(inst, show);
}
