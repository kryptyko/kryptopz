#pragma once

#include <string>

namespace KryptopzLicense {

    enum class LicenseStatus {
        VALID,          // Licencia valida y vigente
        NO_LICENSE,     // No hay archivo de licencia
        CORRUPT,        // Archivo corrupto o firma invalida
        WRONG_HWID,     // La licencia es para otra maquina
        EXPIRED,        // Fecha de expiracion superada
        TAMPERED,       // Fecha del sistema manipulada (rollback)
    };

    struct LicenseResult {
        LicenseStatus status = LicenseStatus::NO_LICENSE;
        long long expiryEpoch = 0;   // Segundos Unix UTC de expiracion (0 si no aplica)
        std::string hwid;            // HWID embebido en la licencia (si aplica)
    };

    const char* StatusToString(LicenseStatus status);

    // Ruta canonica del archivo de licencia (%APPDATA%\Kryptopz\license.lic).
    std::string GetLicenseFilePath();

    // Valida la licencia en disco contra la clave publica embebida,
    // el HWID de la maquina actual y la fecha del sistema.
    LicenseResult Validate();

    // Valida un texto de licencia (2 lineas: payload y firma) contra la clave
    // publica + HWID local + expiracion. Si es valida, la guarda en
    // %APPDATA%\Kryptopz\license.lic y devuelve VALID. Usado por el Injector
    // para activar sin inyectar la DLL.
    LicenseResult WriteLicenseFile(const std::string& content);

    // Genera el payload esperado (para debug/consola). Solo informativo.
    std::string GetHwidFromPayload(const std::string& payload);
}
