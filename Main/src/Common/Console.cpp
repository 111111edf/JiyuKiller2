#include <Windows.h>
#include "Console.h"
#include <consoleapi.h>
#include <cstdio>
void ShowConsole() {
    AllocConsole();
    FILE* f;
    freopen_s(&f, "CONOUT$", "w", stdout);
    freopen_s(&f, "CONOUT$", "w", stderr);
}
