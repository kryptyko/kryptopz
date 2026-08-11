#pragma once

#include <string>

namespace KryptopzLicense {
    // Genera un HWID estable de 64 caracteres hex (SHA-256 de fuentes de hardware).
    std::string GetHWID();

    // Escribe el HWID en %APPDATA%\Kryptopz\hwid.txt para que el comprador lo comparta.
    void WriteHwidFile(const std::string& hwid);

    // Copia un texto (p.ej. el HWID) al portapapeles de Windows (CF_UNICODETEXT).
    void CopyToClipboard(const std::string& text);

    // Lee el texto actual del portapapeles como UTF-8 (vacio si no hay texto).
    std::string GetClipboardText();
}
