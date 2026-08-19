#include <Windows.h>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include <fstream>
#include <iterator>
#include <atomic>
#include "utils.hpp"
#include "xorstr.hpp"
#include "../Client/src/sdk/license/hwid.hpp"
#include "../Client/src/sdk/license/license.hpp"
#include "../tools/license/network.hpp"

#define INJECTOR_VERSION_MAJOR 1
#define INJECTOR_VERSION_MINOR 0
#define INJECTOR_VERSION_PATCH 0
#define INJECTOR_VERSION_STRING "1.0.0"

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

    // ---- Licencia online (worker Cloudflare) ----
    // La DLL sigue siendo el hard-gate offline. El online es una capa delantera
    // del Injector: si no hay red/disponibilidad del worker, se permite entrar
    // con el token (o el offline) y solo se avisa con un warning.

    enum class OnlineStatus {
        CHECKING = 0,   // aun no termino el chequeo
        OK,             // validada online, token vigente
        GRACE,          // sin red -> se procede con el cache/offline
        HARD_FAIL,      // el worker rechazo la licencia (firma/HWID/expirada)
    };

    std::atomic<OnlineStatus> g_onlineStatus{OnlineStatus::CHECKING};

    // Lee las 2 lineas de license.lic (payload + firma) para /activate.
    bool ReadLicenseLines(std::string& payload, std::string& sig) {
        std::string content = ReadFileContent(KryptopzLicense::GetLicenseFilePath());
        if (content.empty())
            return false;
        size_t nl = content.find('\n');
        if (nl == std::string::npos)
            return false;
        payload = content.substr(0, nl);
        if (!payload.empty() && payload.back() == '\r')
            payload.pop_back();
        sig = content.substr(nl + 1);
        if (!sig.empty() && sig.back() == '\r')
            sig.pop_back();
        return !payload.empty() && !sig.empty();
    }

    // Ejecuta el flujo online. Se ejecuta en un thread de fondo para no
    // bloquear el arranque del Injector mientras espera al proceso del juego.
    void CheckLicenseOnline(const std::string& hwid) {
        const std::string token = KryptopzNet::ReadTokenFile();

        if (!token.empty()) {
            KryptopzNet::CheckResult chk = KryptopzNet::CheckToken(token);
            if (chk.status == KryptopzNet::NetStatus::OK && chk.httpStatus == 200) {
                g_onlineStatus.store(OnlineStatus::OK);
                return;
            }
            if (chk.status == KryptopzNet::NetStatus::TIMEOUT ||
                chk.status == KryptopzNet::NetStatus::CONN_ERROR) {
                // Sin red: grace con el token cacheado.
                g_onlineStatus.store(OnlineStatus::GRACE);
                return;
            }
            // Token expirado/invalido -> re-activar.
        }

        std::string payload;
        std::string sig;
        if (!ReadLicenseLines(payload, sig)) {
            g_onlineStatus.store(OnlineStatus::HARD_FAIL);
            return;
        }

        KryptopzNet::ActivateResult act = KryptopzNet::Activate(hwid, payload, sig);
        if (act.status == KryptopzNet::NetStatus::OK && act.httpStatus == 200) {
            KryptopzNet::WriteTokenFile(act.token);
            g_onlineStatus.store(OnlineStatus::OK);
            return;
        }
        if (act.status == KryptopzNet::NetStatus::TIMEOUT ||
            act.status == KryptopzNet::NetStatus::CONN_ERROR) {
            g_onlineStatus.store(OnlineStatus::GRACE);
            return;
        }
        g_onlineStatus.store(OnlineStatus::HARD_FAIL);
    }

    // Muestra el estado del chequeo online y devuelve true si se puede inyectar.
    bool IsOnlineCleared() {
        // Espera (max ~15s) a que el chequeo en background termine.
        for (int i = 0; i < 30 && g_onlineStatus.load() == OnlineStatus::CHECKING; ++i)
            std::this_thread::sleep_for(500ms);

        OnlineStatus st = g_onlineStatus.load();
        if (st == OnlineStatus::OK) {
            std::wcout << L"[+] Licencia verificada online. / License verified online.\n";
            return true;
        }
        if (st == OnlineStatus::GRACE) {
            std::wcout << L"[!] Sin conexion al servidor de licencias. Se procede con el token/offline. / No license server connection. Proceeding with cached token/offline.\n";
            return true;
        }
        if (st == OnlineStatus::HARD_FAIL) {
            std::wcout << L"[-] Licencia rechazada por el servidor (firma, HWID o expiracion). / License rejected by server (signature, HWID or expiry).\n";
            return false;
        }
        return false;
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
        std::wcout << L"[-] No se pudo copiar el HWID automaticamente. Usa la opcion [1] del menu de activacion. / Could not auto-copy. Use option [1] in the activation menu.\n";
    }

    // Si ya hay una licencia valida instalada, inyectar directo (sin menus).
    // If a valid license is already installed, inject directly (no menus).
    bool licenseReady = IsLicenseValid();
    if (!licenseReady) {
        std::wcout << L"===============================================\n";
        std::wcout << L"[Kryptopz] No hay licencia valida instalada. / No valid license installed.\n";
        std::wcout << L"[Kryptopz] HWID: " << ToWide(hwid) << L"\n";

        bool activated = false;
        while (!activated) {
            std::wcout << L"\n--- Menu de activacion / Activation menu ---\n";
            std::wcout << L"[1] Copiar HWID al portapapeles / Copy HWID to clipboard\n";
            std::wcout << L"[2] Pegar licencia desde el portapapeles / Paste license from clipboard\n";
            std::wcout << L"[3] Cargar archivo license.lic (arrastra el archivo, escribe la ruta, o Enter para buscar) / Load license.lic (drag the file, type the path, or Enter to search)\n";
            std::wcout << L"[4] Salir / Exit\n";
            std::wcout << L"Seleccion / Select: ";

            std::string choice;
            if (!std::getline(std::cin, choice))
                return 0;

            if (choice == "1") {
                if (KryptopzLicense::CopyToClipboard(hwid))
                    std::wcout << L"[+] HWID copiado al portapapeles. Envialo con Ctrl+V. / HWID copied. Send with Ctrl+V.\n";
                else
                    std::wcout << L"[-] No se pudo copiar el HWID (portapapeles ocupado). Intenta de nuevo. / Could not copy HWID (clipboard busy). Try again.\n";
            } else if (choice == "2") {
                if (ActivateFromClipboard()) {
                    std::wcout << L"[+] Licencia instalada y valida. / License installed and valid.\n";
                    activated = true;
                } else {
                    std::wcout << L"[-] El portapapeles no contiene una licencia valida para esta maquina. / Clipboard does not contain a valid license for this machine.\n";
                }
            } else if (choice == "3") {
                std::wcout << L"[3] Ruta del archivo (Enter para buscar automaticamente) / File path (Enter to auto-search): ";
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
                    std::wcout << L"[+] Licencia instalada y valida. / License installed and valid.\n";
                    activated = true;
                } else {
                    std::wcout << L"[-] No se pudo instalar la licencia desde esa ubicacion. / Could not install license from that location.\n";
                }
            } else if (choice == "4") {
                return 0;
            } else {
                std::wcout << L"[-] Opcion invalida. / Invalid option.\n";
            }
        }
    }
    // ==========================================================

    // ================= CHECK ONLINE =================
    // Verificacion online against the worker (cloud front-layer). Non-blocking:
    // corre en un thread de fondo mientras se espera al proceso del juego.
    std::thread onlineCheck(CheckLicenseOnline, hwid);
    onlineCheck.detach();

    while (is_running) {
        std::wcout << _XorStrW(L"[+] Looking for process ...") << "\n";
        std::this_thread::sleep_for(5s);
        const auto& game_process{ Injector::findProcesses(_XorStrW(L"ProjectZomboid64.exe")) };
        if (game_process.size() > 0) {
            // Esperamos el veredicto online antes de inyectar (max ~15s).
            if (!IsOnlineCleared()) {
                std::wcout << L"[-] Inyeccion bloqueada por el servidor de licencias. / Injection blocked by the license server.\n";
                std::this_thread::sleep_for(3s);
                return 1;
            }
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
