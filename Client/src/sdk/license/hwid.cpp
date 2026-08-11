#include "hwid.hpp"

#include <Windows.h>
#include <bcrypt.h>
#include <iphlpapi.h>

#include <fstream>
#include <sstream>
#include <iomanip>
#include <vector>
#include <cstdint>
#include <cstring>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "iphlpapi.lib")

namespace KryptopzLicense {

    namespace {

        // --- SHA-256 via BCrypt (no external deps, Windows 7+) ---
        std::vector<unsigned char> Sha256(const void* data, size_t len) {
            std::vector<unsigned char> digest(32, 0);

            BCRYPT_ALG_HANDLE alg = nullptr;
            BCRYPT_HASH_HANDLE hash = nullptr;

            if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0)
                return digest;
            if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) != 0) {
                BCryptCloseAlgorithmProvider(alg, 0);
                return digest;
            }

            BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<void*>(data)), static_cast<ULONG>(len), 0);
            BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0);

            BCryptDestroyHash(hash);
            BCryptCloseAlgorithmProvider(alg, 0);
            return digest;
        }

        std::string HexEncode(const std::vector<unsigned char>& bytes) {
            std::ostringstream oss;
            oss << std::hex << std::setfill('0');
            for (unsigned char b : bytes)
                oss << std::setw(2) << static_cast<unsigned int>(b);
            return oss.str();
        }

        // --- Fuentes de hardware ---
        std::string GetMachineGuid() {
            HKEY key = nullptr;
            std::string result;
            if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Cryptography", 0, KEY_READ, &key) == ERROR_SUCCESS) {
                char buf[128] = {0};
                DWORD size = sizeof(buf);
                DWORD type = 0;
                if (RegQueryValueExA(key, "MachineGuid", nullptr, &type, reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS && type == REG_SZ)
                    result = buf;
                RegCloseKey(key);
            }
            return result;
        }

        std::string GetVolumeSerial() {
            DWORD serial = 0;
            GetVolumeInformationA("C:\\", nullptr, 0, &serial, nullptr, nullptr, nullptr, 0);
            return std::to_string(serial);
        }

        std::string GetCpuId() {
            // Requiere <intrin.h>; __cpuid en x64
            int regs[4] = {0};
            __cpuid(regs, 0);
            int maxId = regs[0];
            std::string vendor;
            {
                int v[4] = {0};
                __cpuid(v, 0);
                vendor.append(reinterpret_cast<const char*>(&v[1]), 4);
                vendor.append(reinterpret_cast<const char*>(&v[3]), 4);
                vendor.append(reinterpret_cast<const char*>(&v[2]), 4);
            }
            int f[4] = {0};
            if (maxId >= 1) {
                __cpuid(f, 1);
            }
            std::ostringstream oss;
            oss << vendor << "-" << f[0] << "-" << f[3];
            return oss.str();
        }

        std::string GetMacAddress() {
            ULONG size = 0;
            if (GetAdaptersInfo(nullptr, &size) != ERROR_BUFFER_OVERFLOW || size == 0)
                return "";
            std::vector<unsigned char> buffer(size);
            auto* info = reinterpret_cast<PIP_ADAPTER_INFO>(buffer.data());
            if (GetAdaptersInfo(info, &size) != ERROR_SUCCESS)
                return "";
            for (auto* a = info; a != nullptr; a = a->Next) {
                if (a->AddressLength == 6 && a->Type != MIB_IF_TYPE_LOOPBACK) {
                    std::ostringstream oss;
                    oss << std::hex << std::setfill('0');
                    for (UINT i = 0; i < a->AddressLength; ++i)
                        oss << std::setw(2) << static_cast<unsigned int>(a->Address[i]);
                    return oss.str();
                }
            }
            return "";
        }
    }

    std::string GetHWID() {
        std::string raw = GetMachineGuid() + "|" + GetVolumeSerial() + "|" + GetCpuId() + "|" + GetMacAddress();
        auto digest = Sha256(raw.data(), raw.size());
        return HexEncode(digest);
    }

    void WriteHwidFile(const std::string& hwid) {
        char buf[MAX_PATH] = {0};
        if (GetEnvironmentVariableA("APPDATA", buf, MAX_PATH) == 0)
            return;
        std::string dir = std::string(buf) + "\\Kryptopz";
        CreateDirectoryA(dir.c_str(), nullptr);
        std::ofstream out(dir + "\\hwid.txt", std::ios::out);
        if (out.is_open())
            out << hwid;
    }

    void CopyToClipboard(const std::string& text) {
        if (text.empty())
            return;

        // Convertir a UTF-16 para CF_UNICODETEXT (clasico y universal).
        int wlen = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
        if (wlen <= 0)
            return;
        std::wstring wtext(wlen, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), &wtext[0], wlen);

        if (!OpenClipboard(nullptr))
            return;
        EmptyClipboard();

        const size_t bytes = (wtext.size() + 1) * sizeof(wchar_t);
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (hMem != nullptr) {
            void* dst = GlobalLock(hMem);
            if (dst != nullptr) {
                memcpy(dst, wtext.c_str(), bytes);
                GlobalUnlock(hMem);
                SetClipboardData(CF_UNICODETEXT, hMem);
            } else {
                GlobalFree(hMem);
            }
        }
        CloseClipboard();
    }

    std::string GetClipboardText() {
        if (!OpenClipboard(nullptr))
            return "";
        std::string result;

        HANDLE hData = GetClipboardData(CF_UNICODETEXT);
        if (hData != nullptr) {
            const wchar_t* wtext = static_cast<const wchar_t*>(GlobalLock(hData));
            if (wtext != nullptr) {
                int len = static_cast<int>(wcslen(wtext));
                int wlen = WideCharToMultiByte(CP_UTF8, 0, wtext, len, nullptr, 0, nullptr, nullptr);
                if (wlen > 0) {
                    result.resize(wlen);
                    WideCharToMultiByte(CP_UTF8, 0, wtext, len, &result[0], wlen, nullptr, nullptr);
                }
                GlobalUnlock(hData);
            }
        }
        CloseClipboard();
        return result;
    }
}
