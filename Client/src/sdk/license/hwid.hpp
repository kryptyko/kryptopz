#pragma once

#include <string>

namespace KryptopzLicense {
    // Genera un HWID estable de 64 caracteres hex (SHA-256 de fuentes de hardware).
    std::string GetHWID();

    // Escribe el HWID en %APPDATA%\Kryptopz\hwid.txt para que el comprador lo comparta.
    void WriteHwidFile(const std::string& hwid);
}
