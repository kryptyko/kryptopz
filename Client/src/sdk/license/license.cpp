#include "license.hpp"
#include "hwid.hpp"
#include "public_key.hpp"

#include <Windows.h>
#include <bcrypt.h>

#include <cstdio>
#include <cstring>
#include <cctype>
#include <algorithm>
#include <charconv>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

namespace KryptopzLicense {

    namespace {

        // --- Rutas ---
        std::string GetAppDataPath() {
            char buf[MAX_PATH] = {0};
            if (GetEnvironmentVariableA("APPDATA", buf, MAX_PATH) == 0)
                return "";
            return std::string(buf);
        }

        std::string GetDllDirectory() {
            HMODULE mod = nullptr;
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   reinterpret_cast<LPCSTR>(&Validate), &mod) == 0) {
                return "";
            }
            char path[MAX_PATH] = {0};
            DWORD len = GetModuleFileNameA(mod, path, MAX_PATH);
            if (len == 0)
                return "";
            std::string p(path);
            size_t slash = p.find_last_of("\\/");
            return (slash == std::string::npos) ? "" : p.substr(0, slash + 1);
        }

        // --- Utilidades ---
        std::string Trim(const std::string& s) {
            size_t start = s.find_first_not_of(" \t\r\n");
            if (start == std::string::npos) return "";
            size_t end = s.find_last_not_of(" \t\r\n");
            return s.substr(start, end - start + 1);
        }

        std::vector<unsigned char> Base64Decode(const std::string& in) {
            static const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            int val[256];
            std::memset(val, -1, sizeof(val));
            for (int i = 0; tbl[i]; ++i) val[static_cast<unsigned char>(tbl[i])] = i;

            std::vector<unsigned char> out;
            int accum = 0, accumBits = 0;
            for (char c : in) {
                if (c == '=' || c == '\n' || c == '\r') continue;
                int d = val[static_cast<unsigned char>(c)];
                if (d < 0) continue;
                accum = (accum << 6) | d;
                accumBits += 6;
                if (accumBits >= 8) {
                    accumBits -= 8;
                    out.push_back(static_cast<unsigned char>((accum >> accumBits) & 0xFF));
                }
            }
            return out;
        }

        // SHA-256 de un buffer (BCrypt)
        bool Sha256(const void* data, size_t len, unsigned char digest[32]) {
            BCRYPT_ALG_HANDLE alg = nullptr;
            BCRYPT_HASH_HANDLE hash = nullptr;
            bool ok = false;

            if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0)
                return false;
            if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) != 0) {
                BCryptCloseAlgorithmProvider(alg, 0);
                return false;
            }
            if (BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<void*>(data)), static_cast<ULONG>(len), 0) == 0 &&
                BCryptFinishHash(hash, digest, 32, 0) == 0) {
                ok = true;
            }
            BCryptDestroyHash(hash);
            BCryptCloseAlgorithmProvider(alg, 0);
            return ok;
        }

        // Verifica firma RSA-2048 PKCS1-SHA256 con la clave publica embebida.
        bool VerifySignature(const std::vector<unsigned char>& signature, const std::string& payload) {
            // Hash del payload
            unsigned char digest[32] = {0};
            if (!Sha256(payload.data(), payload.size(), digest))
                return false;

            // Construir BCRYPT_RSAKEY_BLOB (clave publica)
            BCRYPT_RSAKEY_BLOB blob = {};
            blob.Magic = BCRYPT_RSAPUBLIC_MAGIC;
            blob.BitLength = static_cast<ULONG>(kRsaModulusLen * 8);
            blob.cbPublicExp = static_cast<ULONG>(kRsaExponentLen);
            blob.cbModulus = static_cast<ULONG>(kRsaModulusLen);

            std::vector<unsigned char> keyData(sizeof(blob) + kRsaModulusLen + kRsaExponentLen);
            std::memcpy(keyData.data(), &blob, sizeof(blob));
            size_t off = sizeof(blob);
            std::memcpy(keyData.data() + off, kRsaExponent, kRsaExponentLen); off += kRsaExponentLen;
            std::memcpy(keyData.data() + off, kRsaModulus, kRsaModulusLen);

            BCRYPT_ALG_HANDLE alg = nullptr;
            BCRYPT_KEY_HANDLE key = nullptr;
            if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_RSA_ALGORITHM, nullptr, 0) != 0)
                return false;
            if (BCryptImportKeyPair(alg, nullptr, BCRYPT_RSAPUBLIC_BLOB, &key,
                                    keyData.data(), static_cast<ULONG>(keyData.size()), 0) != 0) {
                BCryptCloseAlgorithmProvider(alg, 0);
                return false;
            }

            BCRYPT_PKCS1_PADDING_INFO padding = {};
            padding.pszAlgId = BCRYPT_SHA256_ALGORITHM;

            NTSTATUS status = BCryptVerifySignature(
                key, &padding, digest, sizeof(digest),
                const_cast<PUCHAR>(signature.data()), static_cast<ULONG>(signature.size()),
                BCRYPT_PAD_PKCS1);

            BCryptDestroyKey(key);
            BCryptCloseAlgorithmProvider(alg, 0);
            return status == 0;
        }

        // --- Anti-rollback (registry) ---
        long long ReadLastSeen() {
            HKEY key = nullptr;
            if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Kryptopz", 0, KEY_READ, &key) != ERROR_SUCCESS)
                return 0;
            DWORD type = 0;
            DWORD size = sizeof(long long);
            long long value = 0;
            if (RegQueryValueExA(key, "LastSeenEpoch", nullptr, &type, reinterpret_cast<LPBYTE>(&value), &size) != ERROR_SUCCESS || type != REG_QWORD)
                value = 0;
            RegCloseKey(key);
            return value;
        }

        void WriteLastSeen(long long epoch) {
            HKEY key = nullptr;
            if (RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\Kryptopz", 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
                return;
            RegSetValueExA(key, "LastSeenEpoch", 0, REG_QWORD, reinterpret_cast<const BYTE*>(&epoch), sizeof(epoch));
            RegCloseKey(key);
        }

        long long UnixNow() {
            return static_cast<long long>(std::time(nullptr));
        }

        // Parsea "KRY1|<hwid>|<epoch>" -> devuelve true si el formato es correcto.
        bool ParsePayload(const std::string& payload, std::string& outHwid, long long& outEpoch) {
            const std::string prefix = "KRY1|";
            if (payload.rfind(prefix, 0) != 0)
                return false;
            std::string rest = payload.substr(prefix.size());
            size_t p1 = rest.find('|');
            if (p1 == std::string::npos)
                return false;
            outHwid = rest.substr(0, p1);
            std::string epochStr = rest.substr(p1 + 1);
            if (outHwid.empty() || epochStr.empty())
                return false;

            // from_chars: sin excepciones (compatible con compilacion /EHs-c- del Injector).
            const char* begin = epochStr.data();
            const char* end = begin + epochStr.size();
            auto res = std::from_chars(begin, end, outEpoch);
            if (res.ec != std::errc() || res.ptr != end)
                return false;
            return true;
        }
    }

    std::string GetLicenseFilePath() {
        std::string appData = GetAppDataPath();
        if (!appData.empty())
            return appData + "\\Kryptopz\\license.lic";
        return GetDllDirectory() + "license.lic";
    }

    const char* StatusToString(LicenseStatus status) {
        switch (status) {
            case LicenseStatus::VALID:       return "VALID";
            case LicenseStatus::NO_LICENSE:  return "NO_LICENSE";
            case LicenseStatus::CORRUPT:     return "CORRUPT";
            case LicenseStatus::WRONG_HWID:  return "WRONG_HWID";
            case LicenseStatus::EXPIRED:     return "EXPIRED";
            case LicenseStatus::TAMPERED:    return "TAMPERED";
        }
        return "UNKNOWN";
    }

    std::string GetHwidFromPayload(const std::string& payload) {
        std::string hwid;
        long long epoch = 0;
        if (ParsePayload(payload, hwid, epoch))
            return hwid;
        return "";
    }

    // Valida payload + firma (2 lineas de un license.lic) contra la clave
    // publica, el HWID local y la fecha. Comparte la logica de Validate().
    LicenseResult ValidateText(const std::string& payloadRaw, const std::string& sigRaw) {
        LicenseResult result;

        std::string payload = Trim(payloadRaw);
        std::string sigB64 = Trim(sigRaw);

        // Firma
        std::vector<unsigned char> signature = Base64Decode(sigB64);
        if (signature.size() != (kRsaModulusLen)) { // RSA-2048 -> firma de 256 bytes
            result.status = LicenseStatus::CORRUPT;
            return result;
        }

        // Verificar firma con clave publica
        if (!VerifySignature(signature, payload)) {
            result.status = LicenseStatus::CORRUPT;
            return result;
        }

        // Parsear payload
        std::string licHwid;
        long long expiryEpoch = 0;
        if (!ParsePayload(payload, licHwid, expiryEpoch)) {
            result.status = LicenseStatus::CORRUPT;
            return result;
        }
        result.hwid = licHwid;
        result.expiryEpoch = expiryEpoch;

        // HWID de la maquina actual (comparacion case-insensitive por si el
        // vendedor firmo un HWID con mayusculas).
        const std::string currentHwid = GetHWID();
        std::string licHwidLower = licHwid;
        std::string curHwidLower = currentHwid;
        std::transform(licHwidLower.begin( ), licHwidLower.end( ), licHwidLower.begin( ),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::transform(curHwidLower.begin( ), curHwidLower.end( ), curHwidLower.begin( ),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (licHwidLower != curHwidLower) {
            result.status = LicenseStatus::WRONG_HWID;
            return result;
        }

        // Anti-rollback: fecha hacia atras
        long long now = UnixNow();
        const long long tolerance = 86400; // 24h
        long long lastSeen = ReadLastSeen();
        if (lastSeen > 0 && now + tolerance < lastSeen) {
            result.status = LicenseStatus::TAMPERED;
            return result;
        }

        // Expiracion
        if (now > expiryEpoch) {
            result.status = LicenseStatus::EXPIRED;
            return result;
        }

        // Actualizar ultima fecha vista (evita extender con reloj hacia atras)
        if (now > lastSeen)
            WriteLastSeen(now);

        result.status = LicenseStatus::VALID;
        return result;
    }

    LicenseResult Validate() {
        LicenseResult result;
        result.status = LicenseStatus::NO_LICENSE;

        const std::string licensePath = GetLicenseFilePath();

        // Leer el archivo (2 lineas: payload y firma)
        std::ifstream file(licensePath);
        if (!file.is_open()) {
            // Fallback: junto a la DLL
            std::ifstream fallback(GetDllDirectory() + "license.lic");
            if (!fallback.is_open())
                return result;
            file.swap(fallback);
        }

        std::string payload;
        std::string sigB64;
        if (!std::getline(file, payload) || !std::getline(file, sigB64)) {
            result.status = LicenseStatus::CORRUPT;
            return result;
        }

        return ValidateText(payload, sigB64);
    }

    LicenseResult WriteLicenseFile(const std::string& content) {
        // El texto pegado debe traer 2 lineas: payload y firma.
        std::istringstream ss(content);
        std::string payload;
        std::string sigB64;
        if (!std::getline(ss, payload) || !std::getline(ss, sigB64)) {
            LicenseResult result;
            result.status = LicenseStatus::CORRUPT;
            return result;
        }
        LicenseResult result = ValidateText(payload, sigB64);
        if (result.status != LicenseStatus::VALID)
            return result;

        // Guardar en la ruta canonica
        const std::string path = GetLicenseFilePath();
        std::string dir = path.substr(0, path.find_last_of("\\/"));
        if (!dir.empty())
            CreateDirectoryA(dir.c_str(), nullptr);

        std::ofstream out(path, std::ios::out | std::ios::trunc);
        if (!out.is_open()) {
            result.status = LicenseStatus::CORRUPT;
            return result;
        }
        out << Trim(payload) << "\n" << Trim(sigB64) << "\n";
        out.close();
        return result;
    }
}
