#include <Windows.h>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include <fstream>
#include <iterator>
#include "utils.hpp"
#include "xorstr.hpp"
#include "../Client/src/sdk/license/hwid.hpp"
#include "../Client/src/sdk/license/license.hpp"

namespace {

    bool IsLicenseValid() {
        KryptopzLicense::LicenseResult r = KryptopzLicense::Validate();
        return r.status == KryptopzLicense::LicenseStatus::VALID;
    }

    std::string ReadFileContent(const std::string& path) {
        std::ifstream f(path);
        if (!f.is_open())
            return "";
        std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        return content;
    }

    std::string TrimQuotes(const std::string& s) {
        size_t b = s.find_first_not_of(" \t\r\n\"");
        if (b == std::string::npos)
            return "";
        size_t e = s.find_last_not_of(" \t\r\n\"");
        return s.substr(b, e - b + 1);
    }

    std::wstring ToWide(const std::string& s) {
        if (s.empty())
            return L"";
        int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
        std::wstring w(len, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], len);
        return w;
    }

    // Busca license.lic en ubicaciones comunes: APPDATA\Kryptopz, carpeta del
    // Injector, Downloads y Escritorio. Si encuentra una valida la instala.
    bool AutoScanLicense() {
        std::vector<std::string> candidates;

        char buf[MAX_PATH] = {0};
        if (GetEnvironmentVariableA("APPDATA", buf, MAX_PATH) != 0)
            candidates.push_back(std::string(buf) + "\\Kryptopz\\license.lic");

        char mod[MAX_PATH] = {0};
        GetModuleFileNameA(nullptr, mod, MAX_PATH);
        std::string exeDir(mod);
        size_t slash = exeDir.find_last_of("\\/");
        if (slash != std::string::npos)
            candidates.push_back(exeDir.substr(0, slash + 1) + "license.lic");

        if (GetEnvironmentVariableA("USERPROFILE", buf, MAX_PATH) != 0) {
            candidates.push_back(std::string(buf) + "\\Downloads\\license.lic");
            candidates.push_back(std::string(buf) + "\\Desktop\\license.lic");
        }

        for (const auto& c : candidates) {
            std::string content = ReadFileContent(c);
            if (content.empty())
                continue;
            KryptopzLicense::LicenseResult r = KryptopzLicense::WriteLicenseFile(content);
            if (r.status == KryptopzLicense::LicenseStatus::VALID)
                return true;
        }
        return false;
    }

    bool ActivateFromClipboard() {
        std::string clip = KryptopzLicense::GetClipboardText();
        if (clip.empty())
            return false;
        KryptopzLicense::LicenseResult r = KryptopzLicense::WriteLicenseFile(clip);
        return r.status == KryptopzLicense::LicenseStatus::VALID;
    }

    bool ActivateFromPath(const std::string& path) {
        std::string content = ReadFileContent(path);
        if (content.empty())
            return false;
        KryptopzLicense::LicenseResult r = KryptopzLicense::WriteLicenseFile(content);
        return r.status == KryptopzLicense::LicenseStatus::VALID;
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

    // ================= ACTIVACION DE LICENCIA =================
    const std::string hwid = KryptopzLicense::GetHWID();
    KryptopzLicense::WriteHwidFile(hwid);

    // Si ya hay una licencia valida instalada, inyectar directo (sin menus).
    if (!IsLicenseValid()) {
        std::wcout << L"===============================================\n";
        std::wcout << L"[Kryptopz] No hay licencia valida instalada.\n";
        std::wcout << L"[Kryptopz] HWID: " << ToWide(hwid) << L"\n";

        bool activated = false;
        while (!activated) {
            std::wcout << L"\n--- Menu de activacion ---\n";
            std::wcout << L"[1] Copiar HWID al portapapeles\n";
            std::wcout << L"[2] Pegar licencia desde el portapapeles\n";
            std::wcout << L"[3] Cargar archivo license.lic (arrastra el archivo a esta ventana, escribe la ruta, o Enter para buscar)\n";
            std::wcout << L"[4] Salir\n";
            std::wcout << L"Seleccion: ";

            std::string choice;
            if (!std::getline(std::cin, choice))
                return 0;

            if (choice == "1") {
                KryptopzLicense::CopyToClipboard(hwid);
                std::wcout << L"[+] HWID copiado al portapapeles. Envialo con Ctrl+V.\n";
            } else if (choice == "2") {
                if (ActivateFromClipboard()) {
                    std::wcout << L"[+] Licencia instalada y valida.\n";
                    activated = true;
                } else {
                    std::wcout << L"[-] El portapapeles no contiene una licencia valida para esta maquina.\n";
                }
            } else if (choice == "3") {
                std::wcout << L"[3] Ruta del archivo (Enter para buscar automaticamente): ";
                std::string input;
                if (!std::getline(std::cin, input))
                    return 0;
                input = TrimQuotes(input);
                bool ok = false;
                if (input.empty())
                    ok = AutoScanLicense();
                else
                    ok = ActivateFromPath(input);
                if (ok) {
                    std::wcout << L"[+] Licencia instalada y valida.\n";
                    activated = true;
                } else {
                    std::wcout << L"[-] No se pudo instalar la licencia desde esa ubicacion.\n";
                }
            } else if (choice == "4") {
                return 0;
            } else {
                std::wcout << L"[-] Opcion invalida.\n";
            }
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
