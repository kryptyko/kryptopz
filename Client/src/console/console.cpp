#include <Windows.h>
#include "console.hpp"

void Console::Alloc() {
#ifndef DISABLE_LOGGING_CONSOLE
    AllocConsole();

    SetConsoleTitleA("Kryptopz - Debug Console");
    #define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004

    FILE *fDummy = NULL;

    freopen_s(&fDummy, "conin$", "r", stdin);
    freopen_s(&fDummy, "conout$", "w", stdout);

    ::ShowWindow(GetConsoleWindow(), SW_SHOW);
#endif
}

void Console::Free() {
#ifndef DISABLE_LOGGING_CONSOLE
    fclose(stdin);
    fclose(stdout);

    ::ShowWindow(GetConsoleWindow(), SW_HIDE);
    FreeConsole();
#endif
}
