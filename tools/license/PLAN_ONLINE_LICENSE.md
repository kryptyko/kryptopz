# Plan: Sistema de Licencias Online (MVP - online-first + offline fallback)

## Resumen
Migrar el sistema de licencias offline (HWID + RSA-2048, `license.lic`) a un modelo **online-first + offline fallback (grace)**:
- El **Injector** valida online contra un worker de Cloudflare (HTTPS, WinHttp).
- El **Worker** verifica la firma RSA del `license.lic` (WebCrypto) y emite un **JWT firmado con HMAC** (`token.jwt`).
- La **DLL** NO cambia: sigue hard-de-gateando offline (backstop). Cero HTTP en el proceso del juego → indetectable en MP.
- El **seller** sigue usando `gen_license.ps1` / `keygen_gui.bat` sin cambios (solo firma el `license.lic`).

---

## Secuencia de pasos (orden estricto)

- [x] **Paso 0** — Generar `public.pem` desde `public_key.hpp` + validar offline con PowerShell/.NET.
      → HECHO: `tools/license/get_pubkey.ps1` (PS 5.1/.NET 4.0, DER SPKI manual con `List[byte]`), `worker/public.pem` (453B) + `worker/license_test.lic`. Doble validación: firma RSA-2048/SHA256/PKCS1 verificada contra (a) key pública de `private.xml` y (b) el DER parseado del PEM (replica de WebCrypto).
- [ ] **Paso 1** — Crear cuenta Cloudflare + Deploy del Worker (`/activate` + `/check` verifican RSA vía WebCrypto).
      → EN CURSO:
      - 1a HECHO: Node.js v24.19.0 LTS instalado (`node-v24.19.0-x64.msi`, hash verificado) + `wrangler` 4.124.0 global (`npm i -g --allow-scripts=esbuild,workerd wrangler`).
      - 1b PENDIENTE (acción usuario): crear cuenta en https://dash.cloudflare.com/sign-up (email + password, verificar email). NO hace falta dominio ni plan de pago.
      - 1c PENDIENTE: `wrangler login` (abre el navegador, autorizar).
      - 1d Worker YA ESCRITO (falta deploy): `tools/license/worker/src/index.ts` (RSA WebCrypto: `RSASSA-PKCS1-v1_5`/`SHA-256` sobre `KRY1|HWID|epoch`, emite JWT HS256 con 15d de TTL + `jti`), `wrangler.toml` (name `kryptopz-license`, `[vars] PUBLIC_KEY` = PEM inline, JWT_SECRET → Secret), `.dev.vars` local generado (NO commiteado). `.gitignore` actualizado (`.dev.vars`, `node_modules/`, `.wrangler/`, `package-lock.json`).
      - Deploy: `npx wrangler deploy` + `npx wrangler secret put JWT_SECRET`.
- [ ] **Paso 2** — Test manual del Worker con `curl` (payload + firma real).
- [x] **Paso 3** — Crear `tools/license/network.{hpp,cpp}` (wrap WinHttp, cero excepciones STL).
      → HECHO: `network.hpp` (API `Activate`/`CheckToken`/token.jwt helpers, `NetStatus`), `network.cpp` (WinHttp síncrono, timeouts 5/5/6s, parseo JSON mínimo con `from_chars`, `/EHs-c-` compatible, `#pragma comment(lib, "winhttp.lib")`). Host `kryptopz-license.kryptyko.workers.dev`.
- [x] **Paso 4** — Integrar el Injector (`Injector.cpp` + `Injector.vcxproj`: online-first + offline grace + menú `[5]/[6]`).
      → HECHO: `Injector.vcxproj` suma `..\tools\license\network.cpp` + `network.hpp`. `Injector.cpp`: `CheckLicenseOnline(hwid)` en thread `detach` (non-blocking) + `IsOnlineCleared()` que espera ≤15s el veredicto antes de inyectar y bloquea solo con `HARD_FAIL` (worker rechaza firma/HWID/exp). Timeouts WinHttp 5/5/6s → sin red = GRACE + warning. El menú `[1..4]` queda sin cambios.
- [x] **Paso 5** — Compilar el Injector solamente (`MSBuild Injector\Injector.vcxproj`).
      → HECHO: 0 errores (solo warnings C4530 esperados por `/EHs-c-`). Binario `Build\Release\InjectorRelease.exe`.
- [ ] **Paso 6** — Test del Injector (online OK / grace offline / menú interactivo).
      → PARCIAL: **network lane verificado** con harness temporal (`test_net.exe`, cl.exe + winhttp.lib): `Activate` → 200 + JWT, `CheckToken` → ok, token inválido → 401 `invalid_token`. **Queda test manual**: activar toggle con licencia real y confirmar que el JWT se guarda en `%APPDATA%\Kryptopz\token.jwt` y que sin red entra en GRACE.
- [x] **Paso 7** — Docs (`README.md` del worker, `kryptopz_memoria.md` §17, vault, `BUYERS_GUIDE.md`).
      → HECHO: `worker/README.md` (endpoints, deploy, seguridad), `kryptopz_memoria.md` §17 nueva subsección "Capa Online", vault `Sistema_Licencias_Kryptopz.md` + sección "Capa Online" + tags, `BUYERS_GUIDE.md` §4 (verificación online para compradores).
      → EXTRA: `GUIA_VENDEDOR.md` + `GUIA_USUARIO_FINAL.md` (2 documentos separados: operativo de ventas con mapa de los 10 escenarios vs guía del usuario final para repartir al cliente).
- [ ] **Paso 8** — Commits (A: worker, B: injector, C: docs).

---

## Lógica de validación del Injector (exacta)

```
GetHWID() + WriteHwidFile() + CopyToClipboard(HWID)       # actual
si !license.lic existe → menú interactivo [1..4]         # sin cambios
si license.lic existe → Validate() (offline RSA)
  != VALID → menú interactivo
  == VALID →
    si token.jwt existe → HttpCheckToken (<4s, background)
      200 ok          → inyectar
      401/expired     → POST /activate
      timeout/no-red  → GRACE OFFLINE → inyectar + warning amarillo
    si !token.jwt      → POST /activate
      200 → guardar token.jwt → inyectar
      403 (HWID/firma expirada) → ERROR crypto → abort
      timeout/no-red → GRACE OFFLINE → inyectar + warning
inyectar DLL
```

NOTA: la DLL (dllmain.cpp) valida offline por encima. El online es una **capa delantera** del Injector. Si el buyer abre el juego sin el Injector (inyección manual), sigue la offline (grace implícita).

---

## Especificación de endpoints

### POST /activate
- **Headers**: `Content-Type: application/json`.
- **Body**: `{ "hwid": "<64hex>", "payload": "KRY1|<HWID>|<epoch>", "signature": "<base64>" }`.
- **Verificación**:
  1. `crypto.subtle.verify("RS256", PUBLIC_KEY, signature, payload)`.
  2. Parsear payload: `KRY1|HWID|epoch`.
  3. `HWID_verificado == hwid` (case-insensitive).
  4. `epoch > now`.
- **200 OK** → `{ "status":"activated", "token":"<jwt>", "expires_in":1296000 }` (JWT: `{sub, exp, iat, jti}` HMAC-SHA256).
- **401/403** → `{ "error":"invalid_payload|wrong_hwid|expired|bad_signature" }`.

### GET /check?token=<jwt>
- Verifica firma HMAC del JWT (`JWT_SECRET`).
- **200** → `{ "ok":true, "expires_at":<epoch> }`.
- **401** → expirado / jti revocado (KV) / firma inválida.

---

## Seguridad
- Worker: `JWT_SECRET` en `.dev.vars` (NO commiteado). `public_key.pem` es safe de commitear.
- `token.jwt` con `exp` corto (15d) y `jti`.
- HTTPS automático (Cloudflare) ; el Inyector usa `https://kryptopz-license.<sub>.workers.dev`.
- Revocación online vía `jti` en KV (opcional v1).

---

## Coste
- Cloudflare Workers Free: 100k req/día. ~8.6k req/día por buyer activo (cada 10 min) → safe para cientos de buyers.
- KV (opcional). $0 si no se usa revocación persistente.

---

## Archivos nuevos (no tocan DLL actual)
- `tools/license/worker/wrangler.toml`
- `tools/license/worker/.dev.vars` (NO commiteado)
- `tools/license/worker/src/index.ts`
- `tools/license/worker/public.pem`
- `tools/license/get_pubkey.ps1`
- `tools/license/network.hpp`
- `tools/license/network.cpp`
- `tools/license/README.md`

## Archivos editados
- `Injector/Injector.vcxproj` (agregar network.cpp + winhttp.lib)
- `Injector/Injector.cpp` (lógica online + menú [5]/[6])
- `kryptopz_memoria.md` §17, vault `Sistema_Licencias_Kryptopz.md`, `BUYERS_GUIDE.md`
