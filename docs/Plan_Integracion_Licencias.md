# Plan de Integración: Sistema de Licencias Offline (HWID + Expiración RSA-2048)

> **Fecha**: 2026-08-08 · **Proyecto**: Kryptopz (Project Zomboid ESP/Radar)
> **Modelo**: Licencia offline firmada · 1 PC por licencia · Períodos 7 / 15 / 30 días

---

## 1. Objetivo

Permitir vender la DLL con protección anti-piratería:
- **HWID lock**: la licencia solo funciona en la máquina para la que fue emitida (1 sola PC).
- **Expiración**: la licencia caduca a los 7/15/30 días según lo que el vendedor decida al generarla.
- **Sin servidor ni internet**: validación 100% offline mediante criptografía asimétrica RSA-2048.

---

## 2. Arquitectura

```mermaid
graph TD
    A[Comprador: inicia el juego] --> B[DLL inyectada OnProcessAttach]
    B --> C{License::Validate}
    C -->|FALLO| D[Motivo en consola + Unload]
    C -->|OK| E[Inicializa hooks + JNI normalmente]
    F[tools/license/gen_license.ps1] --> G[license.lic firmado RSA]
    G --> C
```

### Componentes

| Componente | Ruta | Rol |
|---|---|---|
| Generador de claves | `tools/license/new-key.ps1` | Genera par RSA-2048: `keys/private.xml` (secreto) + `public_key.hpp` (pública) |
| Generador de licencias | `tools/license/gen_license.ps1` | Firma `KRY\|HWID\|epoch` y produce `license.lic` |
| HWID (C++) | `Client/src/sdk/license/hwid.hpp|cpp` | Genera HWID multi-fuente hasheado |
| Validación (C++) | `Client/src/sdk/license/license.hpp|cpp` | Verifica firma RSA + HWID + expiración + anti-rollback |
| Clave pública | `Client/src/sdk/license/public_key.hpp` | Emitida por new-key.ps1 (commiteable) |
| Punto de entrada | `Client/src/dllmain.cpp` | Llama `Validate()` antes de cualquier hook |
| Info en menú | `Client/src/gui/windows/about.hpp` | Muestra estado + fecha de expiración |

---

## 3. Formato de Licencia (`license.lic`)

Archivo en `%APPDATA%\Kryptopz\license.lic` (fallback: carpeta de la DLL).

```
KRY1|<HWID_HEX>|<unixEpochExpiry>
<firma RSA-2048 SHA256 en base64>
```

- **Línea 1 (payload)**: legible, contiene el HWID y la fecha de expiración en segundos Unix UTC.
- **Línea 2 (firma)**: firma RSA-PKCS1v1.5-SHA256 de la línea 1, en base64.
- La DLL verifica la firma con la clave pública embebida. Solo el vendedor (clave privada) puede crear licencias válidas.

---

## 4. HWID (hardware ID)

Fuentes combinadas (a través de `GetHWID()`):
1. **MachineGuid** de `HKLM\SOFTWARE\Microsoft\Cryptography\MachineGuid`.
2. **Volume Serial** de la unidad `C:\` (`GetVolumeInformationA`).
3. **CPUID** (vendor + family/model/stepping + brand string).
4. **MAC address** de la primera NIC física (`GetAdaptersInfo`).

Todo concatenado con separadores y hasheado con **SHA-256** → 64 caracteres hexadecimales.

> **Comportamiento**: si no existe `license.lic` o el HWID no coincide, la DLL imprime el HWID en consola para que el comprador se lo envíe al vendedor.

---

## 5. Anti-rollback (fecha del sistema)

Guardado en `HKCU\Software\Kryptopz\LastSeenEpoch` (QWORD, segundos Unix):
- En cada validación se actualiza al `max(último visto, ahora)`.
- Si `ahora + tolerancia(24h) < último visto` → **TAMPERED** (el reloj se retrocedió).
- Un usuario que expire su licencia no puede extenderla poniendo el reloj atrás.

---

## 6. Flujo de venta (operación manual)

```mermaid
sequenceDiagram
    participant C as Comprador
    participant V as Vendedor (tú)
    C->>V: Envía su HWID (de la consola)
    V->>V: .\gen_license.ps1 -Hwid <HWID> -Days 30
    V->>C: Envía license.lic
    C->>C: Lo coloca en %APPDATA%\Kryptopz\ y juega 30 días
```

### Pasos para emitir claves

```powershell
# 1. Solo una vez: generar el par de claves
.\tools\license\new-key.ps1
#    -> crea keys\private.xml (SECRETO) y public_key.hpp

# 2. Por cada venta:
.\tools\license\gen_license.ps1 -Hwid <HWID> -Days 30
.\tools\license\gen_license.ps1 -Hwid <HWID> -Days 7
.\tools\license\gen_license.ps1 -Hwid <HWID> -Days 15
```

---

## 7. Seguridad y limitaciones conocidas

- **RSA-2048**: no se puede forjar una licencia sin la clave privada (que nunca se distribuye).
- **Obfuscación recomendada (futuro)**: el proyecto ya usa `xorstr.hpp` en el Injector; se puede ofuscar la clave pública y las cadenas del módulo de licencia.
- **Limitación**: un cracker con el binario podría intentar parchear el salto de `Validate()`. Para mitigarlo (futuro) se puede: re-validar periódicamente en el Update loop, o integrar en `esp_radar.cpp`.
- La compilación Release usa `NDEBUG` → el `LOG` está desactivado; el módulo de licencia usa `printf` directo para garantizar la salida en consola.

---

## 8. Archivos afectados / creados

| Acción | Archivo |
|---|---|
| Nuevo | `tools/license/new-key.ps1` |
| Nuevo | `tools/license/gen_license.ps1` |
| Nuevo | `Client/src/sdk/license/hwid.hpp`, `hwid.cpp` |
| Nuevo | `Client/src/sdk/license/license.hpp`, `license.cpp` |
| Nuevo | `Client/src/sdk/license/public_key.hpp` (generado) |
| Modificado | `Client/src/dllmain.cpp` (validación al arrancar) |
| Modificado | `Client/src/gui/windows/about.hpp` (estado + expiración) |
| Modificado | `Client/Kryptopz.vcxproj` (añadir fuentes) |
| Modificado | `.gitignore` (ignorar `keys/`) |

---

## 9. Verificación

1. Compilar `Release x64` → sin errores.
2. Sin licencia → consola imprime `NO_LICENSE` + HWID, DLL se descarga.
3. Generar licencia con tu HWID → carga normal + About muestra la expiración.
4. Licencia de otro HWID → `WRONG_HWID`.
5. Licencia vencida → `EXPIRED`.
6. Reloj hacia atrás → `TAMPERED`.
