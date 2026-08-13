#include <Windows.h>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <iostream>
#include <string>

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

namespace {
    struct LicDialogCtx {
        std::string hwid;
        HWND status = nullptr;
    };

    // El texto del dialogo es bilingue (espanol / ingles).
    // Convierte UTF-8 -> UTF-16 normalizando LF a CRLF (los controles EDIT esperan CRLF).
    static std::wstring MessageToWide(const std::string& s) {
        std::string norm;
        norm.reserve(s.size() + 16);
        for (char c : s) {
            if (c == '\n')
                norm += "\r\n";
            else
                norm += c;
        }
        int len = MultiByteToWideChar(CP_UTF8, 0, norm.c_str(), static_cast<int>(norm.size()), nullptr, 0);
        std::wstring w(len, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, norm.c_str(), static_cast<int>(norm.size()), &w[0], len);
        return w;
    }

    // Dialogo Win32 modal con el HWID seleccionable (EDIT de solo lectura) y boton
    // "Copiar HWID". Reemplaza a MessageBoxA para que el cliente pueda copiar el
    // HWID manualmente (el texto de un MessageBox no es seleccionable).
    static LRESULT CALLBACK LicDialogProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        LicDialogCtx* ctx = reinterpret_cast<LicDialogCtx*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        switch (msg) {
            case WM_COMMAND: {
                const int id = LOWORD(wParam);
                if (id == 1) { // Copiar HWID / Copy HWID
                    if (ctx != nullptr && KryptopzLicense::CopyToClipboard(ctx->hwid)) {
                        if (ctx->status != nullptr)
                            SetWindowTextW(ctx->status, L"[+] HWID copiado al portapapeles. Pega con Ctrl+V. / HWID copied. Paste with Ctrl+V.");
                    } else if (ctx != nullptr && ctx->status != nullptr) {
                        SetWindowTextW(ctx->status, L"[-] No se pudo copiar. Selecciona el HWID y usa Ctrl+C. / Could not copy. Select the HWID and use Ctrl+C.");
                    }
                    return 0;
                }
                if (id == 2) { // OK
                    DestroyWindow(hwnd);
                    return 0;
                }
                break;
            }
            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static void ShowLicenseErrorDialog(const std::string& hwid, const std::string& message) {
        LicDialogCtx ctx;
        ctx.hwid = hwid;

        const HINSTANCE hInst = GetModuleHandleW(nullptr);
        const wchar_t* kClassName = L"KryptopzLicenseDlg";

        WNDCLASSW wc = {};
        wc.lpfnWndProc = LicDialogProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassW(&wc);

        const int w = 560, h = 340;
        RECT rcWork;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &rcWork, 0);
        const int x = rcWork.left + (rcWork.right - rcWork.left - w) / 2;
        const int y = rcWork.top + (rcWork.bottom - rcWork.top - h) / 2;

        HWND hwnd = CreateWindowExW(0, kClassName, L"Kryptopz License",
                                    WS_CAPTION | WS_SYSMENU | WS_OVERLAPPED,
                                    x, y, w, h, nullptr, nullptr, hInst, nullptr);
        if (hwnd == nullptr) {
            // Fallback: si no se pudo crear la ventana, al menos MessageBoxA.
            MessageBoxA(nullptr, message.c_str(), "Kryptopz License", MB_OK | MB_ICONWARNING);
            return;
        }

        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&ctx));

        // EDIT multilinea de solo lectura (seleccionable con el raton / Ctrl+A+C).
        HWND edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr,
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE |
                                    ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | ES_LEFT,
                                    12, 12, w - 24, h - 90, hwnd, nullptr, hInst, nullptr);
        SetWindowTextW(edit, MessageToWide(message).c_str());
        HFONT monoFont = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                     0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");
        SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(monoFont), TRUE);

        const HFONT guiFont = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

        // Estado de la copia automatica / manual.
        ctx.status = CreateWindowExW(0, L"STATIC", L"",
                                     WS_CHILD | WS_VISIBLE | SS_LEFT,
                                     12, h - 74, w - 24, 20, hwnd, nullptr, hInst, nullptr);
        SendMessageW(ctx.status, WM_SETFONT, reinterpret_cast<WPARAM>(guiFont), TRUE);

        // Boton Copiar HWID (id 1) / Copy HWID button (id 1).
        HWND btnCopy = CreateWindowExW(0, L"BUTTON", L"Copiar HWID / Copy HWID",
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                       12, h - 46, 150, 30, hwnd, reinterpret_cast<HMENU>(1), hInst, nullptr);
        SendMessageW(btnCopy, WM_SETFONT, reinterpret_cast<WPARAM>(guiFont), TRUE);

        // Boton OK (id 2).
        HWND btnOk = CreateWindowExW(0, L"BUTTON", L"OK",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                     w - 110, h - 46, 98, 30, hwnd, reinterpret_cast<HMENU>(2), hInst, nullptr);
        SendMessageW(btnOk, WM_SETFONT, reinterpret_cast<WPARAM>(guiFont), TRUE);

        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);

        // Loop modal (procesa solo los mensajes de esta ventana en este hilo).
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (!IsDialogMessageW(hwnd, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }

        DeleteObject(monoFont);
    }
}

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
            std::string reason;
            switch (lic.status) {
                case KryptopzLicense::LicenseStatus::NO_LICENSE:
                    LogLicense("No hay archivo de licencia.\n");
                    reason = "No hay archivo de licencia. / No license file found.";
                    break;
                case KryptopzLicense::LicenseStatus::WRONG_HWID:
                    LogLicense("La licencia es para otra maquina.\n");
                    reason = "La licencia es para otra maquina (HWID no coincide). / License is for another machine (HWID mismatch).";
                    break;
                case KryptopzLicense::LicenseStatus::EXPIRED:
                    LogLicense("Licencia expirada.\n");
                    reason = "Licencia expirada. Contacta al vendedor para renovar. / License expired. Contact the seller to renew.";
                    break;
                case KryptopzLicense::LicenseStatus::TAMPERED:
                    LogLicense("Fecha del sistema manipulada.\n");
                    reason = "Detectada manipulacion de fecha. Revisa el reloj del sistema. / Date tampering detected. Check your system clock.";
                    break;
                default:
                    LogLicense("Archivo corrupto / firma invalida.\n");
                    reason = "Licencia corrupta o firma invalida. Reinstala license.lic. / Corrupt license or invalid signature. Reinstall license.lic.";
                    break;
            }

            // Copiar el HWID al portapapeles automaticamente: el cliente solo
            // tiene que hacer Ctrl+V (sin necesidad de seleccionar nada).
            // Auto-copy HWID to clipboard: the client only needs Ctrl+V.
            const bool copied = KryptopzLicense::CopyToClipboard(hwid);

            std::string message = "Kryptopz - Licencia invalida / Invalid license\n\n" + reason +
                                  "\n\nHWID: " + hwid +
                                  "\nArchivo / File: " + KryptopzLicense::GetLicenseFilePath() +
                                  "\n\nEnvia tu HWID al vendedor para obtener una licencia. / Send your HWID to the seller to get a license.";
            if (copied)
                message += "\n\n[+] HWID copiado al portapapeles. Pega con Ctrl+V. / HWID copied. Paste with Ctrl+V.";
            else
                message += "\n\n[-] No se pudo copiar el HWID automaticamente. Seleccionalo abajo y usa Ctrl+C. / Could not auto-copy HWID. Select it below and use Ctrl+C.";

            ShowLicenseErrorDialog(hwid, message);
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
