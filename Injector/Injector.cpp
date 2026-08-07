#include <Windows.h>
#include <iostream>
#include <string>
#include <thread>
#include "utils.hpp"
#include "xorstr.hpp"

int main(int argc, char* argv[]) {
    wchar_t path[MAX_PATH];
    bool is_running = true;
    GetModuleFileNameW(NULL, path, MAX_PATH);
    std::wstring dll_path(path);
    size_t last_slash = dll_path.find_last_of(L"\\/");
#ifdef _DEBUG
    dll_path = dll_path.substr(0, last_slash + 1) + L"KryptopzDebug.dll";
#else
    dll_path = dll_path.substr(0, last_slash + 1) + L"KryptopzRelease.dll";
#endif
    size_t last_dot = dll_path.find_last_of(L"\\.");
    
    if (argc > 1) {
        int wchars_num = MultiByteToWideChar(CP_UTF8, 0, argv[1], -1, NULL, 0);
        dll_path.resize(wchars_num);
        MultiByteToWideChar(CP_UTF8, 0, argv[1], -1, &dll_path[0], wchars_num);
    }
    
    /*std::wstring file_extension = dll_path.substr(last_dot + 1);
    std::wcout << dll_path << "\n";
    std::wcout << file_extension << "\n";   
    if (file_extension != L"dll") {
        std::wcout << _XorStrW(L"[-] File selected to inject was not a .dll") << "\n";
        std::this_thread::sleep_for(5s);
        ExitProcess(0);
    }*/

    last_slash = dll_path.find_last_of(L"\\/");
    std::wstring dll_name = dll_path.substr(last_slash + 1);

    Injector::enableDebugPrivilege();
    while (is_running) {
        std::wcout << _XorStrW(L"[+] Looking for process ...") << "\n";
        std::this_thread::sleep_for(5s);
        const auto& game_process{ Injector::findProcesses(_XorStrW(L"ProjectZomboid64.exe")) };
        if (game_process.size() > 0) {
            std::wcout << _XorStrW(L"[+] Injecting DLL -> ") << dll_path << "\n";
            for (auto& pid : game_process) {
                std::wcout << _XorStrW(L"[+] Game Process found -> ") << pid << "\n";
                if (!Injector::isInjected(pid, dll_name)) {
                    const bool injection_status = Injector::inject(pid, dll_path);
                    if (injection_status == 0)
                        std::wcout << _XorStrW(L"[-] Failed to inject.") << "\n";
                    else
                        std::wcout << _XorStrW(L"[+] Injected.") << "\n";
                    is_running = false;
                } else {
                    std::wcout << _XorStrW(L"[+] Already injected.") << "\n";
                    is_running = false;
                }
            }
        }
    }

    std::this_thread::sleep_for(3s);
    return 0;
}
