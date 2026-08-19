#pragma once

// Cliente HTTP minimo (WinHttp) para la licencia online del Injector.
// Sin excepciones STL (compatible con /EHs-c- del Injector).
//
// Flujo: activar (POST /activate) o chequear (GET /check) contra el worker
// de Cloudflare. Toda la logica de negocio (firma RSA/HWID/exp) la hace el
// worker; este lado solo transporta y parsea el JSON minimo.

#include <string>

namespace KryptopzNet {

    // Resultado generico de una llamada HTTP.
    enum class NetStatus {
        OK,              // 200 con JSON esperado parseado correctamente
        HTTP_ERROR,      // respuesta HTTP != 200 (error del worker: body con error)
        TIMEOUT,         // timeout de red / sin conexion
        CONN_ERROR,      // error de conexion (DNS, TLS, wWinHttp* fallo)
    };

    // Respuesta de POST /activate
    struct ActivateResult {
        NetStatus status = NetStatus::CONN_ERROR;
        long httpStatus = 0;        // codigo HTTP real (0 si fallo de conexion)
        std::string token;          // JWT (base64url) si success
        long long expiresAt = 0;    // epoch de expiracion del token
        std::string error;          // codigo de error del worker ("" si success)
    };

    // Respuesta de GET /check?token=...
    struct CheckResult {
        NetStatus status = NetStatus::CONN_ERROR;
        long httpStatus = 0;
        bool ok = false;            // token valido y vigente
        long long expiresAt = 0;
        std::string error;
    };

    // POST https://<host>/activate con {hwid, payload, signature} (JSON).
    ActivateResult Activate(const std::string& hwid,
                            const std::string& payload,
                            const std::string& signature);

    // GET https://<host>/check?token=<jwt>. Valida firma HMAC + expiracion.
    CheckResult CheckToken(const std::string& token);

    // Ruta canonica del cache de token online (%APPDATA%\Kryptopz\token.jwt).
    std::string GetTokenFilePath();

    // Lee/guarda el token.jwt en disco. Lee devuelve "" si no existe.
    std::string ReadTokenFile();
    bool WriteTokenFile(const std::string& token);
    bool DeleteTokenFile();
} // namespace KryptopzNet