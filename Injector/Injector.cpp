#include <Windows.h>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include <fstream>
#include <iterator>
#include "utils.hpp"
#include "xorstr.hpp"
#include "license_dialog.hpp"
#include "../Client/src/sdk/license/hwid.hpp"
#include "../Client/src/sdk/license/license.hpp"

#define INJECTOR_VERSION_MAJOR 1
#define INJECTOR_VERSION_MINOR 1
#define INJECTOR_VERSION_PATCH 0
#define INJECTOR_VERSION_STRING "1.1.0"

namespace {

    bool IsLicenseValid() {
        KryptopzLicense::LicenseResult r = KryptopzLicense::Validate();
        return r.status == KryptopzLicense::LicenseStatus::VALID;
    }

    std::wstring ToWide(const std::string& s) {
        if (s.empty())
            return L"";
        int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
        std::wstring w(len, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], len);
        return w;
    }

    // Solo usamos el portapapeles como preseed si tiene aspecto de licencia
    // (primera linea "KRY1|..."); si es otra cosa (p.ej. el HWID que se acaba
    // de auto-copiar) devolvemos vacio.
    bool LooksLikeLicense(const std::string& s) {
        return s.rfind("KRY1|", 0) == 0;
    }

} // namespace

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

    last_slash = dll_path.find_last_of(L"\\/");
    std::wstring dll_name = dll_path.substr(last_slash + 1);

    Injector::enableDebugPrivilege();

    // ================= BANNER DE VERSION =================
    std::wcout << L"===============================================\n";
    std::wcout << L"[Kryptopz] Injector v" << ToWide(INJECTOR_VERSION_STRING) << L" (build " << ToWide(std::string(__DATE__) + " " + __TIME__) << L")\n";
    std::wcout << L"===============================================\n";

    // ================= ACTIVACION DE LICENCIA =================
    const std::string hwid = KryptopzLicense::GetHWID();
    KryptopzLicense::WriteHwidFile(hwid);

    // Copiar el HWID al portapapeles SIEMPRE al arrancar: asi el comprador solo
    // tiene que ir a Discord y pulsar Ctrl+V sin pasar por el menu.
    // Auto-copy the HWID on startup: the buyer only has to Ctrl+V in Discord.
    const bool hwidCopied = KryptopzLicense::CopyToClipboard(hwid);
    std::wcout << L"[Kryptopz] HWID: " << ToWide(hwid) << L"\n";
    if (hwidCopied) {
        std::wcout << L"[+] HWID copiado al portapapeles. Pega con Ctrl+V en Discord. / HWID copied. Paste with Ctrl+V in Discord.\n";
    } else {
        std::wcout << L"[-] No se pudo copiar el HWID automaticamente. Copialo manualmente en la ventana de activacion. / Could not auto-copy HWID. Copy it manually in the activation window.\n";
    }

    // Si ya hay una licencia valida instalada, inyectar directo (sin GUI).
    // If a valid license is already installed, inject directly (no GUI).
    if (!IsLicenseValid()) {
        std::wcout << L"===============================================\n";
        std::wcout << L"[Kryptopz] No hay licencia valida instalada. / No valid license installed.\n";
        std::wcout << L"[Kryptopz] HWID: " << ToWide(hwid) << L"\n";

        // Preseed del campo de pegado con el portapapeles (si ya trae una
        // licencia copiada, el comprador solo pulsa "Activar"). Se ignora si el
        // portapapeles contiene otra cosa (p.ej. el HWID auto-copiado).
        // Pre-fill the paste box with the clipboard (if it already holds a license).
        const std::string clip = KryptopzLicense::GetClipboardText();
        const std::string preseed = LooksLikeLicense(clip) ? clip : "";

        // Dialogo Win32 de activacion: ver HWID, copiarlo, pegar el codigo o
        // arrastrar/cargar el archivo. Si el usuario cancela, el Injector sale.
        // Win32 activation dialog: view HWID, copy it, paste the code or
        // drag/load the file. If the user cancels, the Injector exits.
        if (!LicenseDialog::ShowActivationDialog(hwid, preseed)) {
            std::wcout << L"[-] Activacion cancelada. / Activation cancelled.\n";
            return 0;
        }
    }
    // ==========================================================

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
