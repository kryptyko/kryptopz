#pragma once

// Dialogo Win32 de activacion de licencia para el Injector.
// Se muestra SOLO cuando no hay una licencia valida instalada:
//   - HWID de la maquina en un EDIT solo-lectura seleccionable (raton / Ctrl+A+C)
//     + boton "Copiar HWID".
//   - Campo editable para pegar la licencia (payload + firma, 2 lineas).
//   - Boton "Cargar archivo license.lic..." (GetOpenFileNameW) y soporte de
//     arrastrar-soltar el archivo sobre la ventana (WM_DROPFILES).
//   - Boton "Activar" -> valida con WriteLicenseFile(); si es VALID se guarda
//     en %APPDATA%\Kryptopz\license.lic y el dialogo devuelve true.
//   - Boton "Cancelar" / cierre -> devuelve false (el Injector sale).
//
// Bilingue (espanol/ingles) como el resto del proyecto. Sin excepciones STL
// (compatible con /EHs-c- del Injector).

#include <Windows.h>
#include <commdlg.h>

#include <fstream>
#include <iterator>
#include <string>

#include "../Client/src/sdk/license/hwid.hpp"
#include "../Client/src/sdk/license/license.hpp"

namespace LicenseDialog {

    namespace {

        // UTF-8 -> UTF-16 (usado para poner el raw/path en los controles EDIT).
        std::wstring ToWide(const std::string& s) {
            if (s.empty())
                return L"";
            const int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
            std::wstring w(len, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], len);
            return w;
        }

        std::string ToUtf8(const std::wstring& w) {
            if (w.empty())
                return "";
            const int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()),
                                                nullptr, 0, nullptr, nullptr);
            std::string s(len, '\0');
            WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()),
                                &s[0], len, nullptr, nullptr);
            return s;
        }

        // Normaliza LF -> CRLF para los controles EDIT (esperan CRLF).
        std::wstring NormW(const std::wstring& s) {
            std::wstring out;
            out.reserve(s.size() + 8);
            for (wchar_t c : s) {
                if (c == L'\n')
                    out += L"\r\n";
                else
                    out += c;
            }
            return out;
        }

        // Lee el contenido del EDIT como UTF-8.
        std::string GetEditTextUtf8(HWND edit) {
            const int len = GetWindowTextLengthW(edit);
            if (len <= 0)
                return "";
            std::wstring w(static_cast<size_t>(len) + 1, L'\0');
            GetWindowTextW(edit, &w[0], len + 1);
            w.resize(static_cast<size_t>(len));
            return ToUtf8(w);
        }

        // Mensaje bilingue segun el estado de la validacion.
        std::wstring StatusMessageW(KryptopzLicense::LicenseStatus status) {
            switch (status) {
                case KryptopzLicense::LicenseStatus::VALID:
                    return L"[+] Licencia instalada y valida. / License installed and valid.";
                case KryptopzLicense::LicenseStatus::NO_LICENSE:
                    return L"[-] No hay licencia. Pega el codigo o carga el archivo. / No license. Paste the code or load the file.";
                case KryptopzLicense::LicenseStatus::CORRUPT:
                    return L"[-] Codigo invalido o corrupto (firma no valida). / Invalid or corrupt code (bad signature).";
                case KryptopzLicense::LicenseStatus::WRONG_HWID:
                    return L"[-] El codigo es para otra maquina (HWID no coincide). / Code is for another machine (HWID mismatch).";
                case KryptopzLicense::LicenseStatus::EXPIRED:
                    return L"[-] La licencia esta vencida. / The license has expired.";
                case KryptopzLicense::LicenseStatus::TAMPERED:
                    return L"[-] Reloj del sistema manipulado (fecha hacia atras). / System clock tampered (time set back).";
            }
            return L"[-] Error desconocido. / Unknown error.";
        }

        struct DialogCtx {
            const std::string* hwid = nullptr;
            HWND hwidEdit = nullptr;
            HWND licenseEdit = nullptr;
            HWND status = nullptr;
            bool activated = false;
            const wchar_t* className = L"KryptopzActivationDlg";
        };

        void SetStatus(DialogCtx* ctx, const std::wstring& text) {
            if (ctx != nullptr && ctx->status != nullptr)
                SetWindowTextW(ctx->status, text.c_str());
        }

        // Intenta activar con el contenido del campo de pegado. Devuelve true si
        // la licencia fue VALID y quedo guardada en disco.
        bool TryActivate(DialogCtx* ctx) {
            if (ctx == nullptr || ctx->licenseEdit == nullptr)
                return false;
            std::string content = GetEditTextUtf8(ctx->licenseEdit);
            if (content.empty()) {
                SetStatus(ctx, StatusMessageW(KryptopzLicense::LicenseStatus::NO_LICENSE));
                return false;
            }
            const KryptopzLicense::LicenseResult r = KryptopzLicense::WriteLicenseFile(content);
            SetStatus(ctx, StatusMessageW(r.status));
            if (r.status == KryptopzLicense::LicenseStatus::VALID)
                ctx->activated = true;
            return ctx->activated;
        }

        // Carga un archivo license.lic en el campo de pegado y lo valida. Si es
        // VALID cierra el dialogo (el Injector continuara a la inyeccion).
        void LoadFileIntoDialog(DialogCtx* ctx, const std::string& path) {
            if (ctx == nullptr || ctx->licenseEdit == nullptr)
                return;
            std::ifstream f(path);
            std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            if (!content.empty())
                SetWindowTextW(ctx->licenseEdit, NormW(ToWide(content)).c_str());
            if (TryActivate(ctx))
                DestroyWindow(GetParent(ctx->licenseEdit));
        }

        LRESULT CALLBACK ActivationDialogProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
            DialogCtx* ctx = reinterpret_cast<DialogCtx*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            switch (msg) {
                case WM_COMMAND: {
                    const int id = LOWORD(wParam);
                    if (id == 1) { // Copiar HWID / Copy HWID
                        if (ctx != nullptr && ctx->hwid != nullptr && KryptopzLicense::CopyToClipboard(*ctx->hwid))
                            SetStatus(ctx, L"[+] HWID copiado. Envialo con Ctrl+V. / HWID copied. Send with Ctrl+V.");
                        else
                            SetStatus(ctx, L"[-] No se pudo copiar. Selecciona el HWID y usa Ctrl+C. / Could not copy. Select the HWID and use Ctrl+C.");
                        return 0;
                    }
                    if (id == 2) { // Activar / Activate
                        TryActivate(ctx);
                        if (ctx != nullptr && ctx->activated)
                            DestroyWindow(hwnd);
                        return 0;
                    }
                    if (id == 3) { // Cargar archivo license.lic / Load license file
                        OPENFILENAMEW ofn = {};
                        wchar_t file[MAX_PATH] = L"";
                        ofn.lStructSize = sizeof(ofn);
                        ofn.hwndOwner = hwnd;
                        ofn.lpstrFilter = L"License files (*.lic)\0*.lic\0All files (*.*)\0*.*\0\0";
                        ofn.lpstrFile = file;
                        ofn.nMaxFile = MAX_PATH;
                        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
                        if (GetOpenFileNameW(&ofn) != 0 && ctx != nullptr) {
                            int len = WideCharToMultiByte(CP_UTF8, 0, file, -1, nullptr, 0, nullptr, nullptr);
                            std::string path(len > 0 ? static_cast<size_t>(len - 1) : 0, '\0');
                            if (len > 1)
                                WideCharToMultiByte(CP_UTF8, 0, file, -1, &path[0], len, nullptr, nullptr);
                            if (!path.empty())
                                LoadFileIntoDialog(ctx, path);
                        }
                        return 0;
                    }
                    if (id == 4) { // Cancelar / Cancel
                        DestroyWindow(hwnd);
                        return 0;
                    }
                    break;
                }
                case WM_DROPFILES: {
                    if (ctx != nullptr) {
                        HDROP hDrop = reinterpret_cast<HDROP>(wParam);
                        wchar_t file[MAX_PATH] = L"";
                        if (DragQueryFileW(hDrop, 0, file, MAX_PATH) > 0) {
                            int len = WideCharToMultiByte(CP_UTF8, 0, file, -1, nullptr, 0, nullptr, nullptr);
                            std::string path(len > 0 ? static_cast<size_t>(len - 1) : 0, '\0');
                            if (len > 1)
                                WideCharToMultiByte(CP_UTF8, 0, file, -1, &path[0], len, nullptr, nullptr);
                            if (!path.empty())
                                LoadFileIntoDialog(ctx, path);
                        }
                        DragFinish(hDrop);
                    }
                    return 0;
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
    }

    // Abre el dialogo de activacion. Devuelve true si el usuario instalo una
    // licencia VALID (guardada en disco). El Injector debe salir si devuelve false.
    bool ShowActivationDialog(const std::string& hwid, const std::string& preseed) {
        const HINSTANCE hInst = GetModuleHandleW(nullptr);
        const wchar_t* kClassName = L"KryptopzActivationDlg";

        WNDCLASSW wc = {};
        wc.lpfnWndProc = ActivationDialogProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassW(&wc);

        const int w = 600, h = 430;
        RECT rcWork;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &rcWork, 0);
        const int x = rcWork.left + (rcWork.right - rcWork.left - w) / 2;
        const int y = rcWork.top + (rcWork.bottom - rcWork.top - h) / 2;

        HWND hwnd = CreateWindowExW(0, kClassName, L"Kryptopz - Activacion de Licencia / License Activation",
                                    WS_CAPTION | WS_SYSMENU | WS_OVERLAPPED,
                                    x, y, w, h, nullptr, nullptr, hInst, nullptr);
        if (hwnd == nullptr)
            return false;

        DragAcceptFiles(hwnd, TRUE);

        DialogCtx ctx;
        ctx.hwid = &hwid;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&ctx));

        const HFONT guiFont = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        const HFONT monoFont = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                            0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");

        // Tu HWID / Your HWID
        HWND lblHwid = CreateWindowExW(0, L"STATIC", L"Tu HWID / Your HWID:",
                                       WS_CHILD | WS_VISIBLE | SS_LEFT,
                                       12, 12, w - 24, 18, hwnd, nullptr, hInst, nullptr);
        SendMessageW(lblHwid, WM_SETFONT, reinterpret_cast<WPARAM>(guiFont), TRUE);

        ctx.hwidEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr,
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE |
                                       ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | ES_LEFT,
                                       12, 32, w - 24, 28, hwnd, nullptr, hInst, nullptr);
        // Auto-seleccion: el comprador solo tiene que Ctrl+C.
        SetWindowTextW(ctx.hwidEdit, NormW(ToWide(hwid)).c_str());
        SendMessageW(ctx.hwidEdit, EM_SETSEL, 0, -1);
        SendMessageW(ctx.hwidEdit, WM_SETFONT, reinterpret_cast<WPARAM>(monoFont), TRUE);

        HWND btnCopy = CreateWindowExW(0, L"BUTTON", L"Copiar HWID / Copy HWID",
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                       12, 66, 180, 28, hwnd, reinterpret_cast<HMENU>(1), hInst, nullptr);
        SendMessageW(btnCopy, WM_SETFONT, reinterpret_cast<WPARAM>(guiFont), TRUE);

        // Pega tu licencia / Paste your license
        HWND lblLic = CreateWindowExW(0, L"STATIC", L"Pega tu licencia (2 lineas) o arrastra el archivo / Paste your license (2 lines) or drag the file:",
                                      WS_CHILD | WS_VISIBLE | SS_LEFT,
                                      12, 102, w - 24, 18, hwnd, nullptr, hInst, nullptr);
        SendMessageW(lblLic, WM_SETFONT, reinterpret_cast<WPARAM>(guiFont), TRUE);

        ctx.licenseEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr,
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE |
                                          ES_AUTOVSCROLL | WS_VSCROLL | ES_LEFT,
                                          12, 122, w - 24, 150, hwnd, nullptr, hInst, nullptr);
        if (!preseed.empty())
            SetWindowTextW(ctx.licenseEdit, NormW(ToWide(preseed)).c_str());
        SendMessageW(ctx.licenseEdit, WM_SETFONT, reinterpret_cast<WPARAM>(monoFont), TRUE);

        // Cargar archivo / Load file
        HWND btnFile = CreateWindowExW(0, L"BUTTON", L"Cargar archivo license.lic / Load license file...",
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                       12, 278, 250, 30, hwnd, reinterpret_cast<HMENU>(3), hInst, nullptr);
        SendMessageW(btnFile, WM_SETFONT, reinterpret_cast<WPARAM>(guiFont), TRUE);

        // Estado de la validacion / validation status
        ctx.status = CreateWindowExW(0, L"STATIC", L"",
                                     WS_CHILD | WS_VISIBLE | SS_LEFT,
                                     12, 316, w - 24, 22, hwnd, nullptr, hInst, nullptr);
        SendMessageW(ctx.status, WM_SETFONT, reinterpret_cast<WPARAM>(guiFont), TRUE);

        // Activar / Activate (id 2) - Cancelar / Cancel (id 4)
        HWND btnActivate = CreateWindowExW(0, L"BUTTON", L"Activar / Activate",
                                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                           w - 220, h - 52, 130, 32, hwnd, reinterpret_cast<HMENU>(2), hInst, nullptr);
        SendMessageW(btnActivate, WM_SETFONT, reinterpret_cast<WPARAM>(guiFont), TRUE);

        HWND btnCancel = CreateWindowExW(0, L"BUTTON", L"Cancelar / Cancel",
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                         w - 122, h - 52, 110, 32, hwnd, reinterpret_cast<HMENU>(4), hInst, nullptr);
        SendMessageW(btnCancel, WM_SETFONT, reinterpret_cast<WPARAM>(guiFont), TRUE);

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
        return ctx.activated;
    }

} // namespace LicenseDialog