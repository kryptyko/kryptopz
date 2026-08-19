# Kryptopz — Guía del Vendedor / Operativo de Ventas

> Uso interno. Cómo generar licencias, enviarlas, y qué verás en cada escenario
> del comprador (offline + capa online). Completar siempre junto con
> `GUIA_USUARIO_FINAL.md` (que sí se reparte al cliente).

---

## 1. Generar una licencia (emisión)

Hay **dos formas**, las dos siguen vigentes y NO dependen de la capa online
(la clave privada `keys/private.xml` es la misma de siempre).

### Opción A — GUI (recomendada, Windows)
```powershell
.\tools\license\keygen_gui.bat
```
- Se abre una ventana: pega el HWID del comprador (botón **Pegar / Paste** lo
  autodetecta del portapapeles si es 64 hex), elige **7 / 15 / 30 días**, y
  **Generar Licencia / Generate License**.
- Luego **Copiar al Portapapeles** (para enviar por Discord) o
  **Guardar .lic...** (para enviar como archivo).

### Opción B — CLI (scriptable / sin GUI)
```powershell
.\tools\license\gen_license.ps1 -Hwid <HWID_64hex> -Days 30
.\tools\license\gen_license.ps1 -Hwid <HWID_64hex> -Days 30 -OutPath C:\ventas\cliente_A.lic
```
Escribe en la consola el HWID, la duración y la fecha de expiración local.

> Requisito único: `keys/private.xml` debe existir (lo crea `new-key.ps1`, una vez,
> SIEMPRE en la máquina del vendedor; nunca compartirlo).

---

## 2. Cómo obtener el HWID (para firmar)

Pídele al comprador que ejecute el Injector una vez (o que abra el juego con la
DLL). La consola imprime el HWID y **lo copia solo al portapapeles**; además lo
guarda en `%APPDATA%\Kryptopz\hwid.txt`. Solo pídele: **"Ctrl+V en Discord"**.

- Formato: 64 caracteres hex (`^[0-9A-Fa-f]{64}$`). Si el texto que manda no
  cumple eso, no es el HWID (está mandando otra cosa).

---

## 3. Formato que se envía al comprador

Una licencia son **2 líneas** (las DOS se deben enviar juntas):

```text
KRY1|<HWID>|<epoch_expiración>
<sig_rsa_base64>
```

Envío típico (vía web/Discord):
- **Opción texto**: copiar del GUI como "2 líneas" → el comprador pega con `[2]`.
- **Opción archivo**: enviar el `.lic` → el comprador usa `[3]` (drag&drop / ruta /
  Enter auto-scan).

---

## 4. Mapa de escenarios posibles del comprador

> El Injector tiene 2 capas de validación: **offline** (firma RSA + HWID + fecha,
> la DLL también la aplica en el juego) y **online** (worker Cloudflare, solo en el
> Injector). El online es una "capa delantera": sin red NO bloquea (GRACE).

| # | Escenario del comprador | Qué muestra el Injector | Resultado |
|---|---|---|---|
| 1 | **Usuario nuevo, sin `license.lic`** | Menú interactivo `[1..4]` | Espera activación [menú] |
| 2 | **Recibe y pega la licencia por texto** (opción `[2]`) | `[+] Licencia instalada y valida.` | Inyecta |
| 3 | **Recibe el `.lic` y lo carga** (opción `[3]`, drag/drop o Enter) | `[+] Licencia instalada y valida.` | Inyecta |
| 4 | **Licencia válida + primera vez online** (sin `token.jwt`) | `[+] Licencia verificada online.` tras `POST /activate` 200 | Inyecta + crea `token.jwt` |
| 5 | **Licencia válida + token cacheado** (relanza) | `[+] Licencia verificada online.` tras `GET /check` 200 | Inyecta (sin re-activar) |
| 6 | **Sin internet / worker caído** | Aviso amarillo `[!] Sin conexion al servidor de licencias...` | **Inyecta igual** (GRACE = offline sigue siendo el backstop) |
| 7 | **Worker rechaza la licencia** (HARD_FAIL) | `[-] Licencia rechazada por el servidor...` + exit 1 | **Bloquea la inyección** |
| 8 | **Licencia vencida / otro HWID / firmada con otra clave (CORRUPT)** | `[-] No hay licencia valida` → menú | Re-activar con una nueva |
| 9 | **Reloj del sistema retrocedido (TAMPERED)** | Menú (`No hay licencia valida`) | Revisar la fecha del PC |
| 10 | **Juego abierto con la DLL ya inyectada** | `[+] Already injected.` | Nada que hacer (ya está dentro) |

- **Los escenarios 1–3 y 8–9 dependen de la capa OFFLINE** (siempre presente).
- **Los escenarios 4–7 dependen de la capa ONLINE** (worker Cloudflare).
- El HARD_FAIL (7) normalmente es **inalcanzable** con la misma clave pública que
  firmó la licencia: solo aparece si el worker usa una `PUBLIC_KEY` distinta de la
  que el vendedor usa para firmar (rotación de claves / error de deploy).

---

## 5. Verificación rápida del estado del worker (online)

```powershell
# Activar con una firma real (prueba /activate)
$body = '{"hwid":"<HWID>","payload":"KRY1|<HWID>|<epoch_futuro>","signature":"<sig>"}'
curl.exe -s -X POST "https://kryptopz-license.kryptyko.workers.dev/activate" -H "Content-Type: application/json" -d $body

# Chequear un token (prueba /check)
curl.exe -s "https://kryptopz-license.kryptyko.workers.dev/check?token=<jwt>"
```
- Si el worker no responde: el comprador entra en GRACE e inyecta igualmente.
- Errores típicos de `/activate`: `invalid_json`, `missing_fields`,
  `invalid_payload`, `wrong_hwid`, `expired`, `bad_signature`.

---

## 6. Debug de una venta que falla (troubleshooting)

1. ¿El usuario ve el **menú**? → la licencia no está instalada o no pasa el offline:
   - Chequea el HWID que firmaste vs el de la máquina (consola/HWID.txt).
   - Chequea que pegó/cargó la licencia correcta (2 líneas exactas).
   - Chequea la fecha del sistema del comprador (no debe estar atrasada).
2. ¿El usuario ve **warning amarillo de conexión**? → sin red o worker caído; **NO es
   un problema de licencia**, entra igual (GRACE). Verifica `https://kryptopz-license.kryptyko.workers.dev`.
3. ¿El usuario ve **"rechazada por el servidor"**? → el worker rechazó la firma/HWID:
   - Verifica que `worker/wrangler.toml` → `[vars] PUBLIC_KEY` sea la pública de
     `keys/private.xml` actual. Si rotaste claves, re-deploya el worker.
4. ¿El usuario reporta **"Already injected"** continuo? → el juego ya tiene la DLL.

### Archivos que puedes pedirle para debuggeo
- `%APPDATA%\Kryptopz\hwid.txt` → HWID real de la máquina.
- `%APPDATA%\Kryptopz\license.lic` → licencia instalada (2 líneas).
- `%APPDATA%\Kryptopz\token.jwt` → token online cacheado (no compartir por Discord
  "abiertamente": acorta el TTL pero es legítimo pedirlo para debug).

---

## 7. Checklist post-venta (verificación interna)

```text
[ ] La licencia se firmó con keys/private.xml (la misma de siempre).
[ ] El HWID del .lic coincide con el hwid.txt del comprador (case-insensitive).
[ ] La expiración es > ahora (no vender licencias vencidas).
[ ] El comprador entró: online OK o GRACE (amarillo) -> inyectó.
[ ] No compartió la private.xml / no subió token.jwt a ningún lado.
```

---

## 8. Notas relacionadas

- Guía del usuario final (para repartir): `tools/license/GUIA_USUARIO_FINAL.md`.
- Guía anti-falso-positivo (Defender): `BUYERS_GUIDE.md` (raíz).
- Detalle técnico completo (worker, endpoints, flujo OK/GRACE/HARD_FAIL):
  vault → [[Sistema_Licencias_Kryptopz]] y `kryptopz_memoria.md` §17.
- Plan de implementación online: `tools/license/PLAN_ONLINE_LICENSE.md`.