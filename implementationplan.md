# Plan de Implementación: Restaurar source funcional + Re-aplicar features paso a paso

> **PROGRESO (actualizado 13/08/2026 00:05)**
> - ✅ **Fase 1** completada: source restaurado a `00a0ff2` (v0.3.10), tag `v0.3.10-funcional`.
> - ✅ **Fase 2 - Paso 1 (Fix HWID)** completada: commit `b3d1642`.
> - ✅ **Fase 2 - Paso 1b (Fix public_key)** completada: commit `f81a21a`.
> - ⛔ **Fase 2 - Paso 2 (Request Loot MP)** **CANCELADO** por decisión del usuario.
> - ✅ **Fase 2 - Paso 3 (Unlimited Ammo SP+MP)** completada: commit `b91c146`.
> - ✅ **Fase 2 - Paso 4 (Pestaña Render + limpieza)** completada: commit `51d5a10`. Nuevo `render.hpp` con pestaña Render; se eliminaron "ESP Calibrate" (UI) y "Brujula en Pantalla" (`bScreenCompass`/`RenderScreenCompass` por completo). DLL + Injector compilados y archivados.
> - ✅ **Fase 2 - Paso 4b (player.hpp limpio)** completada: commit `e64e4d7`.
> - ✅ **Fase 2 - Paso 5-6 (GUI licencias + diálogo HWID copiable, bilingüe ES/EN)** completada: commit `66e3842`. `keygen_gui.bat/.ps1` (Windows Forms ventas), `gen_license.ps1` con `ToLowerInvariant`, Injector con auto-copia HWID + menú bilingüe, `dllmain.cpp` con diálogo Win32 de HWID seleccionable + botón "Copiar HWID" + motivo por status. DLL (1,218,048) + Injector (105,472) compilados y archivados.
> - ✅ **Fase 2 completa** (paso 2 cancelado por decisión del usuario).
> - ⏭️ Pendiente: **Fase 3 (Tag final + memoria Obsidian + verificación)**.

## Contexto / Problema
- El último source **real commiteado** es `00a0ff2` (11/08 07:09, v0.3.10) — el único source con Item ESP/radar **funcional** garantizado en git.
- La v0.4.1 (binaria que funciona) **nunca se commiteó**; solo existe como binario. El source que la produjo era trabajo sin commitear, ya perdido/mezclado.
- El working tree actual contiene un refactor roto (`ScanCache`/`s_scan` + "Render sin Mutex" de v0.4.2) que **rompe el radar de items y zombies**.
- **Regla de oro**: TODO paso es reversible (commit + snapshot DLL + Obsidian).

## Fase 1 — Restaurar source base funcional (v0.3.10)
1. `git reset --hard 00a0ff2` (borra el working tree roto).
2. `git tag v0.3.10-funcional`.
3. Compilar Release x64 → verificar 0 errores → **probar Item ESP + radar**.
4. Archivar snapshot DLL + actualizar memoria Obsidian.

> Todas las features posteriores están catalogadas (abajo) y viven como diff `00a0ff2..a41f403`, así que **nada se pierde**.

## Fase 2 — Re-aplicar features UNA POR UNA (commit + compilar + probar cada una)

| # | Feature | Archivos a tocar | Toggle/Uso |
|---|---|---|---|
| **1** | **Fix HWID v0.4.1** (quitar MAC, `CopyToClipboard`→`bool`) | `license/hwid.cpp`, `hwid.hpp`, `license.cpp` | Compatibilidad licencia actual |
| **2** | **Request Loot (MP)** | `esp_radar.cpp/hpp`, `items.hpp`, `hooks.cpp`, `hook_opengl.cpp` | Botón Items + `Ctrl+Shift+F8` |
| **3** | **Unlimited Ammo** | `esp_radar.cpp/hpp`, `player.hpp`, `hook_opengl.cpp`, `config_store.hpp` | Checkbox Player |
| **4** | **Pestaña Render** (menú reorg) | `gui.cpp`, `render.hpp` (nuevo) | Pestaña Render |
| **5** | **GUI tool de licencias** | `tools/license/keygen_gui.bat/ps1`, `gen_license.ps1`, `Injector.cpp` | Tool externo + menú activación |
| **6** | **Diálogo licencia HWID copiable (DLL)** | `dllmain.cpp` | Error de licencia |

### NO se re-aplica
El refactor `ScanCache`/`s_scan` + "Render sin Mutex ni Deep Copies" de v0.4.2 (causa del bug). Cada feature se implementa **sin** reintroducir esa arquitectura rota.

## Fase 3 — Verificación final
- Source = v0.3.10 + features individuales, todo commiteado y reversible.
- `git tag v0.4.1-reconstruida` al final.
- Memoria Obsidian actualizada con el punto de reversión de cada paso.

## Punto de reversión permanente
- `git reset --hard v0.3.10-funcional` + DLL en `Build\Release\archive\` = volver a base funcional en cualquier momento.
