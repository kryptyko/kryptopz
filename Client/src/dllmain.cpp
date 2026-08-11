#include <Windows.h>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <iostream>

#include "console/console.hpp"

#include "hooks/hooks.hpp"
#include "utils/utils.hpp"

#include "dependencies/minhook/MinHook.h"
#include "sdk/kryptopz_java.hpp"
#include "sdk/license/hwid.hpp"
#include "sdk/license/license.hpp"
#include "sdk/config_store.hpp"

DWORD WINAPI OnProcessAttach(LPVOID lpParam);
DWORD WINAPI OnProcessDetach(LPVOID lpParam);

// La consola/LOG estan desactivados en Release (NDEBUG).
// Usamos printf directo para que el estado de la licencia siempre se vea.
static void LogLicense(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);

        U::SetRenderingBackend(OPENGL);

        HANDLE hHandle = CreateThread(NULL, 0, OnProcessAttach, hinstDLL, 0, NULL);
        if (hHandle != NULL) {
            CloseHandle(hHandle);
        }
    } else if (fdwReason == DLL_PROCESS_DETACH && !lpReserved) {
        OnProcessDetach(NULL);
    }

    return TRUE;
}

DWORD WINAPI OnProcessAttach(LPVOID lpParam) {
    Console::Alloc();

    // ================= LICENCIA =================
    {
        std::string hwid = KryptopzLicense::GetHWID();
        KryptopzLicense::WriteHwidFile(hwid);

        LogLicense("==============================\n");
        LogLicense("[Licencia] HWID: %s\n", hwid.c_str());
        LogLicense("[Licencia] Archivo: %s\n", KryptopzLicense::GetLicenseFilePath().c_str());

        KryptopzLicense::LicenseResult lic = KryptopzLicense::Validate();
        LogLicense("[Licencia] Estado: %s\n", KryptopzLicense::StatusToString(lic.status));

        bool valid = (lic.status == KryptopzLicense::LicenseStatus::VALID);
        if (valid) {
            long long remaining = lic.expiryEpoch - static_cast<long long>(std::time(nullptr));
            long long days = remaining / 86400;
            long long hours = (remaining % 86400) / 3600;
            LogLicense("[Licencia] Valida. Restantes: %lldd %lldh\n", days, hours);
        } else {
            LogLicense("[Licencia] [!] Invalida.\n");
            std::string message = "Kryptopz - Licencia invalida\n\nHWID: " + hwid +
                                  "\nArchivo: " + KryptopzLicense::GetLicenseFilePath() +
                                  "\n\nEnvia tu HWID al vendedor para obtener una licencia.";
            switch (lic.status) {
                case KryptopzLicense::LicenseStatus::NO_LICENSE:
                    LogLicense("No hay archivo de licencia.\n");
                    break;
                case KryptopzLicense::LicenseStatus::WRONG_HWID:
                    LogLicense("La licencia es para otra maquina.\n");
                    message = "Kryptopz - Licencia invalida\n\nLa licencia es para otra maquina (HWID no coincide).";
                    break;
                case KryptopzLicense::LicenseStatus::EXPIRED:
                    LogLicense("Licencia expirada.\n");
                    message = "Kryptopz - Licencia expirada\n\nContacta al vendedor para renovar.";
                    break;
                case KryptopzLicense::LicenseStatus::TAMPERED:
                    LogLicense("Fecha del sistema manipulada.\n");
                    message = "Kryptopz - Detectada manipulacion de fecha\n\nRevisa el reloj del sistema e intenta de nuevo.";
                    break;
                default:
                    LogLicense("Archivo corrupto / firma invalida.\n");
                    message = "Kryptopz - Licencia corrupta o firma invalida\n\nReinstala el archivo license.lic.";
                    break;
            }
            MessageBoxA(nullptr, message.c_str(), "Kryptopz License", MB_OK | MB_ICONWARNING);
            FreeLibraryAndExitThread(reinterpret_cast<HMODULE>(lpParam), 0);
        }
        LogLicense("==============================\n");
    }
    // ============================================

    // Cargar configuracion persistida (toggles, visuales, dev mode)
    KryptopzConfig::Load();

    LogLicense("[+] Rendering backend: %s\n", U::RenderingBackendToStr());
    if (U::GetRenderingBackend() == NONE) {
        LogLicense("[!] Looks like you forgot to set a backend. Will unload after pressing enter...\n");
        std::cin.get();
        FreeLibraryAndExitThread(reinterpret_cast<HMODULE>(lpParam), 0);
    }

    MH_Initialize();
    H::Init();
    KryptopzJava::Initialize();
    return 0;
}

DWORD WINAPI OnProcessDetach(LPVOID lpParam) {
    KryptopzConfig::Save();
    H::Free();
    MH_Uninitialize();
    KryptopzJava::Destroy();
    Console::Free();
    return 0;
}
