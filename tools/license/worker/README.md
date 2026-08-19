# Kryptopz License Worker (Cloudflare Worker)

Capa de validación **online** del sistema de licencias Kryptopz. Verifica la firma
RSA-2048/SHA-256 del `license.lic` offline (WebCrypto) y emite un **JWT HS256**
de vida corta que el Injector cachea como `token.jwt`.

- La DLL del juego NO toca red: el online vive solo en el Injector (frontal).
- El worker NUNCA tiene la clave privada; solo la clave pública (`PUBLIC_KEY`).

## Endpoints

| Método | Ruta | Body / Query | Respuesta |
|---|---|---|---|
| POST | `/activate` | `{ "hwid", "payload", "signature" }` | `200 {status, token, expires_in, expires_at}` |
| GET | `/check` | `?token=<jwt>` | `200 {ok, expires_at}` |

Errores de negocio: `401 { error: "invalid_json|missing_fields|invalid_payload|wrong_hwid|expired|bad_signature" }`.

## Despliegue

```powershell
cd tools/license/worker
# 1. Autenticarse (una vez)
npx wrangler login

# 2. Secret JWT (32+ bytes aleatorios; NUNCA commitear)
npx wrangler secret put JWT_SECRET   # pegar el valor por stdin

# 3. Publicar
npx wrangler deploy
```

- `PUBLIC_KEY` (PEM SPKI) vive en `wrangler.toml` `[vars]` (safe de commitear).
- `.dev.vars` tiene el JWT_SECRET local para `wrangler dev` (ignorado por git).
- URL del worker: `https://kryptopz-license.<subdominio>.workers.dev`

## Generar `public.pem` (al rotar la clave RSA del seller)

```powershell
cd tools/license
.\get_pubkey.ps1    # lee keys/private.xml -> worker/public.pem + worker/license_test.lic (default-test)
```

Valida offline la firma antes de salir (PS 5.1 / .NET 4.0, DER SPKI manual).

## Test manual (curl)

```powershell
# Activar con una firma real
$payload = "KRY1|<HWID>|<epoch_futuro>"
$sig = "<base64>"
$body = @{ hwid = "<HWID>"; payload = $payload; signature = $sig } | ConvertTo-Json
curl.exe -s -X POST "https://kryptopz-license.<sub>.workers.dev/activate" -H "Content-Type: application/json" -d $body

# Chequear token
curl.exe -s "https://kryptopz-license.<sub>.workers.dev/check?token=<jwt>"
```

## Seguridad

- `JWT_SECRET`: Cloudflare Secret (no en el repo).
- `token.jwt` TTL 15 días (`ACTIVATION_TTL_SECONDS` para overrides).
- Revocación online vía `jti` en KV (opcional, no implementada en v1).
- Límite de cuerpo 4 KB (`MAX_BODY`).