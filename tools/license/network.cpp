#include "network.hpp"

#include <Windows.h>
#include <winhttp.h>

#include <charconv>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#pragma comment(lib, "winhttp.lib")

namespace KryptopzNet {

    namespace {

        const wchar_t* kHost = L"kryptopz-license.kryptyko.workers.dev";
        const int kPort = 443;
        const wchar_t* kPathActivate = L"/activate";
        const wchar_t* kPathCheck = L"/check";

        // Timeouts (ms). La validacion online NUNCA debe bloquear el arranque.
        const DWORD kConnectTimeout = 5000;
        const DWORD kSendTimeout = 5000;
        const DWORD kReceiveTimeout = 6000;

        std::string GetAppDataPath() {
            char buf[MAX_PATH] = {0};
            if (GetEnvironmentVariableA("APPDATA", buf, MAX_PATH) == 0)
                return "";
            return std::string(buf);
        }

        // Lee el campo string simple de un JSON de respuesta: busca
        // "<key>": "..." hasta la comilla de cierre. Sin excepciones.
        bool JsonString(const std::string& body, const char* key, std::string& out) {
            std::string needle("\"");
            needle += key;
            needle += "\":";
            size_t start = body.find(needle);
            if (start == std::string::npos)
                return false;
            size_t colon = body.find(':', start + needle.size() - 1);
            if (colon == std::string::npos)
                return false;
            size_t q1 = body.find('"', colon);
            if (q1 == std::string::npos)
                return false;
            size_t q2 = body.find('"', q1 + 1);
            if (q2 == std::string::npos)
                return false;
            out = body.substr(q1 + 1, q2 - q1 - 1);
            return true;
        }

        // Lee '<key>": <numero>'. from_chars: sin excepciones.
        bool JsonNumber(const std::string& body, const char* key, long long& out) {
            std::string needle("\"");
            needle += key;
            needle += "\":";
            size_t pos = body.find(needle);
            if (pos == std::string::npos)
                return false;
            pos += needle.size();
            const char* begin = body.data() + pos;
            const char* end = body.data() + body.size();
            auto res = std::from_chars(begin, end, out);
            return res.ec == std::errc() && res.ptr > begin;
        }

        bool JsonBool(const std::string& body, const char* key, bool& out) {
            std::string needle("\"");
            needle += key;
            needle += "\":";
            size_t pos = body.find(needle);
            if (pos == std::string::npos)
                return false;
            pos += needle.size();
            out = (body.compare(pos, 4, "true") == 0);
            return true;
        }

        // Ejecuta una peticion HTTPS sincrona y devuelve el body + codigo HTTP.
        // Devuelve NetStatus::OK si hubo respuesta HTTP (aunque sea error de
        // negocio del worker); TIMEOUT/CONN_ERROR si fallo la red.
        NetStatus HttpRequest(bool post, const std::wstring& path,
                              const std::string& body,
                              long& outHttpStatus, std::string& outBody) {
            outHttpStatus = 0;
            outBody.clear();

            HINTERNET session = WinHttpOpen(L"KryptopzInjector/1.0.3",
                                            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
            if (!session) {
                DWORD err = GetLastError();
                (void)err;
                return NetStatus::CONN_ERROR;
            }

            WinHttpSetTimeouts(session, kConnectTimeout, kSendTimeout,
                               kReceiveTimeout, kReceiveTimeout);

            HINTERNET connect = WinHttpConnect(session, kHost, kPort, 0);
            if (!connect) {
                WinHttpCloseHandle(session);
                return NetStatus::CONN_ERROR;
            }

            DWORD flags = WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH;
            const wchar_t* verb = post ? L"POST" : L"GET";
            HINTERNET request = WinHttpOpenRequest(connect, verb, path.c_str(),
                                                   nullptr, WINHTTP_NO_REFERER,
                                                   WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
            if (!request) {
                WinHttpCloseHandle(connect);
                WinHttpCloseHandle(session);
                return NetStatus::CONN_ERROR;
            }

            LPCWSTR extraHeaders = post
                ? L"Content-Type: application/json\r\n"
                : NULL;

            BOOL sent = WinHttpSendRequest(request, extraHeaders,
                                           post ? static_cast<DWORD>(wcslen(extraHeaders)) : -1L,
                                           const_cast<char*>(body.data()),
                                           post ? static_cast<DWORD>(body.size()) : 0,
                                           post ? static_cast<DWORD>(body.size()) : 0, 0);
            if (!sent) {
                WinHttpCloseHandle(request);
                WinHttpCloseHandle(connect);
                WinHttpCloseHandle(session);
                return NetStatus::CONN_ERROR; // timeout/DNS/TLS -> tratar como sin conexion
            }

            BOOL received = WinHttpReceiveResponse(request, nullptr);
            if (!received) {
                WinHttpCloseHandle(request);
                WinHttpCloseHandle(connect);
                WinHttpCloseHandle(session);
                return NetStatus::CONN_ERROR;
            }

            DWORD status = 0;
            DWORD statusLen = sizeof(status);
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusLen,
                                WINHTTP_NO_HEADER_INDEX);
            outHttpStatus = static_cast<long>(status);

            // Leer todo el body.
            char buffer[4096];
            DWORD read = 0;
            while (WinHttpReadData(request, buffer, sizeof(buffer), &read) && read > 0) {
                outBody.append(buffer, read);
                read = 0;
            }

            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            WinHttpCloseHandle(session);
            return NetStatus::OK;
        }

        std::wstring ToWide(const std::string& s) {
            if (s.empty())
                return L"";
            int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
            std::wstring w(len, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], len);
            return w;
        }

        // Construye "https://host/check?token=<jwt>".
        std::wstring BuildCheckPath(const std::string& token) {
            std::wstring path(kPathCheck);
            path += L"?token=";
            path += ToWide(token);
            return path;
        }

        std::string ReadFile(const std::string& path) {
            std::ifstream f(path);
            if (!f.is_open())
                return "";
            std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            return content;
        }

        bool WriteFile(const std::string& path, const std::string& content) {
            std::string dir = path.substr(0, path.find_last_of("\\/"));
            if (!dir.empty())
                CreateDirectoryA(dir.c_str(), nullptr);
            std::ofstream out(path, std::ios::out | std::ios::trunc);
            if (!out.is_open())
                return false;
            out << content;
            out.close();
            return true;
        }
    } // namespace

    ActivateResult Activate(const std::string& hwid,
                            const std::string& payload,
                            const std::string& signature) {
        ActivateResult result;

        // JSON body. Los valores son hex/base64/pipes -> sin escape necesario.
        std::string body = "{\"hwid\":\"";
        body += hwid;
        body += "\",\"payload\":\"";
        body += payload;
        body += "\",\"signature\":\"";
        body += signature;
        body += "\"}";

        long http = 0;
        std::string resp;
        result.status = HttpRequest(true, kPathActivate, body, http, resp);
        result.httpStatus = http;

        if (result.status != NetStatus::OK)
            return result; // TIMEOUT/CONN_ERROR -> grace offline en el caller

        if (http == 200) {
            JsonString(resp, "token", result.token);
            JsonNumber(resp, "expires_at", result.expiresAt);
            if (result.token.empty())
                result.status = NetStatus::HTTP_ERROR;
        } else {
            result.status = NetStatus::HTTP_ERROR;
            JsonString(resp, "error", result.error);
        }
        return result;
    }

    CheckResult CheckToken(const std::string& token) {
        CheckResult result;

        long http = 0;
        std::string resp;
        result.status = HttpRequest(false, BuildCheckPath(token), std::string(), http, resp);
        result.httpStatus = http;

        if (result.status != NetStatus::OK)
            return result;

        if (http == 200) {
            JsonBool(resp, "ok", result.ok);
            JsonNumber(resp, "expires_at", result.expiresAt);
            if (!result.ok)
                result.status = NetStatus::HTTP_ERROR;
        } else {
            result.status = NetStatus::HTTP_ERROR;
            JsonString(resp, "error", result.error);
        }
        return result;
    }

    std::string GetTokenFilePath() {
        std::string appData = GetAppDataPath();
        if (!appData.empty())
            return appData + "\\Kryptopz\\token.jwt";
        return "token.jwt";
    }

    std::string ReadTokenFile() {
        return ReadFile(GetTokenFilePath());
    }

    bool WriteTokenFile(const std::string& token) {
        return WriteFile(GetTokenFilePath(), token);
    }

    bool DeleteTokenFile() {
        return DeleteFileA(GetTokenFilePath().c_str()) != FALSE;
    }
} // namespace KryptopzNet