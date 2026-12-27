#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "frontend/frontend.h"

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    Memory memory({});
    return runDisplay(memory);
}
