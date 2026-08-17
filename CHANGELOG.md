# Kryptopz — Changelog / Plan de Implementación

> Este documento es a la vez **plan de implementación** y **changelog**: registra
> cada cambio propuesto y realizado. Cada feature se implementa **una a una**, se
> prueba, se aprueba por el usuario y se commitea de forma atómica (se puede
> revertir por separado). Tras cada fase se actualiza este archivo y la memoria
> del vault.

## Convenciones
- **Flujo por fase**: implementar → compilar (MSBuild Release x64) → archivar DLL
  (`archive_dll.bat`) → commit atómico → test en juego → aprobación del usuario.
- **Revert**: `git revert <hash>` (si ya se commiteó) o `git checkout -- <archivo>`
  (si no). La DLL archivada permite restaurar el build anterior con `Injector.exe`.
- **Versión**: `version.hpp` → `KRYPTOPZ_VERSION_STRING`. Snapshot:
  `Client\Build\Release\archive\KryptopzRelease_v{version}_{timestamp}.dll`.
- **Memoria**: cada feature funcional relevante → nota individual en el vault
  (`F:\memoria\memoria\`) + resumen/wikilink en `kryptopz_memoria.md`.

---

## Fases de la iteración actual: Features portadas de EtherMenu

| Fase | Feature | Riesgo | Estado | Versión |
|---|---|---|---|---|
| 0 | Base limpia (commit mapa v0.3.18–20) | — | ✅ aprobado | v0.3.20 |
| 1 | Optimal Calories / Weight | Bajo | ⚠️ SP-only (ancla peso) | v0.3.21 |
| 2 | No Recoil (incl. alwaysKnockdown) | Bajo | ✅ aprobado | v0.3.21 |
| 3 | Set Kills / Hours Survived | Bajo | ⏳ pendiente | v0.3.21 |
| 4 | Unlimited Condition + AutoRepair | Medio | ⏳ pendiente | v0.3.21 |
| 5 | Safe Teleport | Medio-Alto | ✅ aprobado | v0.3.22 |
| 6 | Extra Damage (cap 100) | Medio | ⏳ pendiente | v0.3.21 |

Estados: ⏳ pendiente · 🔧 en curso · ✅ aprobado · ❌ revertido · ⚠️ con observaciones

---

## Fase 0 — Base limpia (commit del working tree del mapa)

**Objetivo**: dejar el árbol de git limpio commitando las features del mapa
(v0.3.18–v0.3.20) que quedaron sin commitear, para que cada feature nueva se
pueda revertir de forma atómica.

- [x] Verificar estado de git (`git status`) — cambios del mapa presentes.
- [x] Commit: `Map Players ALL + Cache TTL + Refresco Radio v0.3.20`
- [x] Verificar árbol limpio (`git status --short`).
- [x] Archivar DLL base (opcional): `archive_dll.bat ... '0.3.20'`.

**Riesgo / Mitigación**: ninguno (solo limpieza). Si algo sale mal → `git reset --soft HEAD^` mantiene los cambios.

**Commit**: `170a2be` · **Snapshot**: — · **Aprobado**: ✅ 2026-08-15

---

## Fase 1 — Optimal Calories / Weight

**Objetivo**: mantener calorías y peso del jugador en valores óptimos
(calorías 1200, peso 80) por frame, mismo patrón que No Bad Moodles.

> **⚠️ Corrección post-implementación (análisis del source)**: el peso/calorías
> quedan **anclados** al objetivo mientras el toggle esté ON — **NO** suben/bajan
> de peso progresivamente. **Es SP-only**: en MP el cliente no corre
> `updateCalories()`/`setWeight` (Nutrition.java:62/168, gateados por
> `!GameClient.client`) y el server envía `PlayerStatsPacket` con `nutrition.load()`
> cada ~1s (`statsUpdateLimit=1000ms`, NetworkPlayerManager.java:11) → pisaría
> nuestros valores. Útil como "no perder peso en supervivencia larga" en SP.

**Nuevas variables** (`esp_radar.hpp`):
- `bOptimalCalories` (default `false`), `fOptimalCalories` (default `1200`)
- `bOptimalWeight` (default `false`), `fOptimalWeight` (default `80`)

**Métodos JNI** (verificados en `zombie/characters/BodyDamage/Nutrition.java`):
- `IsoPlayer.getNutrition()` :6768 → `Nutrition.setCalories(F)V` :307 (clamp [-2200,3700])
- `Nutrition.setWeight(D)V` :339 (clamp ≥35)

**Archivos a tocar**:
- [x] `esp_radar.hpp` — vars + declaración `ApplyOptimalNutrition(JNIEnv*)`
- [x] `esp_radar.cpp` — implementación (cache global refs + early-exit + `JNILocalFrameGuard`); aplicar solo si el valor actual está fuera del objetivo; llamada en `Update()` (50ms) junto a `ApplyNoBadMoodles`
- [x] `player.hpp` — 2 checkboxes + 2 sliders en Player
- [x] `config_store.hpp` — persistencia
- [x] `version.hpp` — v0.3.21

**Checklist de prueba** (en juego):
- [ ] Activar Optimal Calories → moodle de calorías se mantiene estable/óptimo.
- [ ] Activar Optimal Weight → peso se estabiliza en 80.
- [ ] Apagar → valores vuelven a fluctuar normalmente.
- [ ] HUD debug (Ctrl+Shift+F9): sin excepciones JNI acumuladas.

**Riesgo / Mitigación**: bajo, pero **SP-only**. El peso/calorías se anclan (no se
corrigen) y en MP el server los pisa cada ~1s (`PlayerStatsPacket`), así que no
funciona como cheat de peso en servidores ajenos. Indetectable en ambos casos
(solo escritura de un objeto local).

**Commit**: `Optimal Calories/Weight v0.3.21: setCalories(1200)+setWeight(80) por frame`
**Snapshot**: `KryptopzRelease.dll_v0.3.21_20260815_113711.dll` · **Aprobado**: ⏳ pendiente de test en juego

---

## Fase 2 — No Recoil (incl. alwaysKnockdown)

**Objetivo**: eliminar el retroceso de las armas de fuego y maximizar la puntería.
Incluye `setAlwaysKnockdown(true)` (decisión del usuario: siempre derriba).

**Nuevas variables**:
- `bNoRecoil` (default `false`)

**Métodos JNI** (verificados en `zombie/inventory/types/HandWeapon.java`):
- `getPrimaryHandItem()` (patrón `ApplyUnlimitedAmmo`) + `IsInstanceOf(HandWeapon)`
- `setRecoilDelay(I)V` :1583 · `setCriticalChance(F)V` :1495
- `setAimingTime(I)V` :1930 · `setAlwaysKnockdown(Z)V` :1394
- Restauración OFF con getters: `getRecoilDelay()I` :1567, `getCriticalChance()F` :1499, `getAimingTime()I` :1926, `isAlwaysKnockdown()Z` :1386

**Archivos a tocar**:
- [x] `esp_radar.hpp` — var + declaración `ApplyNoRecoil(JNIEnv*)`
- [x] `esp_radar.cpp` — implementación (cache global refs + transición ON/OFF; restaura al cambiar de arma y al apagar vía global ref + cache por fullType)
- [x] `hook_opengl.cpp` — llamada por frame
- [x] `player.hpp` — checkbox
- [x] `config_store.hpp` — persistencia
- [x] `version.hpp` — v0.3.21

**Checklist de prueba**:
- [x] Disparar con arma de fuego → sin retroceso, crosshair estable.
- [ ] `setAlwaysKnockdown` → los zombis golpeados caen siempre.
- [ ] Apagar → recoil/knockdown vuelven a la normalidad.

**⚠️ Fix aplicado (bug de disparo)**: `setRecoilDelay(0)` causaba `0/0=NaN` en
`SwipeStatePlayer.singleShootSpeed` (PZMath.java:392 `max(0.5,NaN)=NaN`) → la
animación del disparo se congelaba → solo 1 tiro + pose de disparo clavada
("semisentado") hasta soltar el botón y re-apuntar. **Fix**: `setRecoilDelay(1)`
(mínimo no-cero) → `singleShootSpeed` sano y cadencia casi instantánea igual.

**Riesgo / Mitigación**: bajo. El server nunca serializa recoil/knockdown
(`WeaponHit` solo lleva daño/rango/fuerza/dirección). Indetectable en MP.

**Commit**: `Fix No Recoil v0.3.21: setRecoilDelay(1) en vez de 0 (evita NaN en singleShootSpeed)`
**Snapshot**: `KryptopzRelease.dll_v0.3.21_20260815_125534.dll` · **Aprobado**: ✅ 2026-08-15

**Checklist de prueba** (resultado):
- [x] Disparo continuo funcionando (mantener botón) sin animación rota.
- [x] `setAlwaysKnockdown` → zombis caen siempre.
- [x] Apagar → recoil/knockdown vuelven a la normalidad.

### Cómo revertir la Fase 2 (No Recoil)
- **Código**: `git revert 8030bbc` vuelve al estado `985d35f` (No Recoil con
  `setRecoilDelay(0)`, que tenía el bug de disparo); `git revert 985d35f` elimina
  la feature completa.
- **DLL**: `Injector.exe "Client\Build\Release\archive\KryptopzRelease_v0.3.21_20260815_123138.dll"`
  (pre-fix, con el bug) o el build previo a la feature si se quisiera.
- **Snapshots involucrados**:
  - `KryptopzRelease.dll_v0.3.21_20260815_123138.dll` → v0.3.21 con `setRecoilDelay(0)` (bug de disparo).
  - `KryptopzRelease.dll_v0.3.21_20260815_125534.dll` → v0.3.21 con `setRecoilDelay(1)` (fix, aprobado).

---

## Fase 3 — Set Kills / Hours Survived

**Objetivo**: fijar el contador de zombis matados y las horas de supervivencia (one-shot).

**Nuevas variables**:
- One-shot: `bSetKillsPending` + `iKillsValue`; `bSetHoursPending` + `iHoursValue`

**Métodos JNI**:
- `IsoGameCharacter.setZombieKills(I)V` :3414
- `IsoPlayer.setHoursSurvived(D)V` :7949

**Archivos a tocar**:
- [ ] `esp_radar.hpp` — vars + función one-shot
- [ ] `esp_radar.cpp` — consumir flags en `Update()` (50ms)
- [ ] `player.hpp` — 2 inputs numéricos + 2 botones
- [ ] `config_store.hpp` — no persistente (one-shot)
- [ ] `version.hpp` — v0.3.21

**Checklist de prueba**:
- [ ] Poner kills = 5000 → contador del HUD del juego cambia.
- [ ] Poner horas = 24 → horas de supervivencia cambian.
- [ ] En MP: documentar si el server lo pisa en el siguiente kill.

**Riesgo / Mitigación**: bajo, pero en MP el contador de kills puede ser
server-side → se sobrescribe con cada kill real. Solo SP 100% garantizado.

**Commit**: `Set Kills/Hours v0.3.21: one-shot setZombieKills + setHoursSurvived`
**Snapshot**: — · **Aprobado**: ⏳

---

## Fase 4 — Unlimited Condition + AutoRepair

**Objetivo**: los ítems/armas nunca se rompen y se auto-reparan
(condición máx, sin agujeros/sangre/suciedad/mojado/infección).

**Nuevas variables**:
- `bUnlimitedCondition` (default `false`), `bAutoRepairItems` (default `false`)

**Métodos JNI** (verificados en `zombie/inventory/InventoryItem.java` y `ItemVisual.java`):
- `InventoryItem.setCondition(I)V` :3020 · `getConditionMax()I` :2550 · `setHaveBeenRepaired(I)V` :3429
- `setBroken(Z)V` :3479 · `setWet(Z)V` :3884 · `setInfected(Z)V` :4041
- `getVisual()` :2330 → `ItemVisual.removeHole(I)V` :677 · `removeBlood()V` :697 · `removeDirt()V` :703
- Sync al server: `SyncItemFieldsPacket.setData([Ljava/lang/Object;)V` + `sendToServer(PacketType)V` (mismo patrón que UnlimitedAmmo; `processServer` aplica sin validar → el ítem reparado persiste al dropearlo y lo ven los demás).

**Archivos a tocar**:
- [x] `esp_radar.hpp` — vars + declaración `ApplyItemRepair(JNIEnv*)`
- [x] `esp_radar.cpp` — implementación con **throttling ~1s** (no por frame; iterar inventario es costoso, mismo patrón del escaneo de ítems)
- [x] `hook_opengl.cpp` — llamada por frame (la función hace throttle interno)
- [x] `player.hpp` — 2 checkboxes
- [x] `config_store.hpp` — persistencia
- [x] `version.hpp` — v0.3.21

**Checklist de prueba**:
- [ ] Condición de un arma/ítem nunca baja de máx.
- [ ] Con AutoRepair: ítems rotos/sucios/sangrados se reparan solos.
- [ ] Sin throttling visible: sin micro-freezes al abrir inventario.

**Riesgo / Mitigación**: medio. El estado de ítems es mayormente client-side;
`SyncItemFieldsPacket` ya se usa en UnlimitedAmmo. Indetectable en MP. El
throttling evita el costo de iterar el inventario por frame.

**Commit**: `Unlimited Condition + AutoRepair v0.3.21: items nunca se rompen + auto-reparacion`
**Snapshot**: `KryptopzRelease.dll_v0.3.21_20260815_133004.dll` · **Aprobado**: ⏳

---

## Fase 5 — Safe Teleport

**Objetivo**: teletransportar al jugador local a (X, Y) de forma **suave**
(pasos de `fTeleportSpeed` tiles/s, no en 1 tile fijo) hacia un destino elegido
**con clic**: en el mundo visible (Shift+clic izq.) o en el mapa M (clic izq.).
Cada paso viaja por el sync normal (`IsoPlayer.update → sendPlayer2`), así el
server ve movimiento rápido legítimo (≤20 t/s de `AntiCheatSpeed` → no kickea).

**Nuevas variables** (`esp_radar.hpp`):
- `bTeleportArm` (default `false`, persistido), `fTeleportSpeed` (default `15`, 1–19)
- `bTeleportPending`, `fTeleportTargetX`, `fTeleportTargetY`

**Métodos JNI** (verificados en source descompilado):
- Destino (mundo): `UIManager.getTileFromMouse(DDD)Lzombie/iso/Vector2;` (UIManager.java:466)
  con coords **CON zoom** `Mouse.getX()/getY()` (Mouse.java:65-71) y `z = floor(getZ())`.
  `GameKeyboard.isKeyDown(I)Z` (LSHIFT=42, RSHIFT=54 LWJGL).
- Destino (mapa M): `UIWorldMap.getAPIv1().mouseToWorldX()/mouseToWorldY()`.
- Movimiento: `IsoMovingObject.setX/setY/setLastX/setLastY(F)F`.
- Salir del vehículo: `IsoPlayer.ensureNotInVehicle()` (patrón `TeleportPacket`).
- Terrain check por paso: `IsoWorld.instance.getCell().getGridSquare(x,y,z)` →
  null/`isSolid()`/`isBlockedTo` aborta (criterio `AntiCheatNoClip.checkPathClamp`).

**Archivos a tocar**:
- [x] `esp_radar.hpp` — vars + declaración `ApplyWorldMapTeleport(JNIEnv*)`
- [x] `esp_radar.cpp` — implementación (~:2259): detección de clic (mapa M +
  Shift+clic mundo), destino, movimiento smooth con terrain-check
- [x] `hook_opengl.cpp` — llamada por frame (líneas 60/75)
- [x] `player.hpp` — sección "Safe Teleport" (toggle + slider velocidad + texto de uso)
- [x] `config_store.hpp` — persistencia `bTeleportArm`/`fTeleportSpeed`
- [x] `version.hpp` — v0.3.22

**⚠️ Fixes durante la implementación**:
1. **Compilación**: falta `)` en `ensure(...setLastY...)` (esp_radar.cpp) → C2760.
2. **Compilación**: `JNI_FALSE/JNI_TRUE` no declarados en el jni.h local → comparar con 0.
3. **Bug funcional "solo teleporta hacia el oeste"**: `getTileFromMouse` espera coords
   CON zoom (`Mouse.getX() = x*zoom`). Se pasaban `getXA/getYA` (sin zoom) → a zoom≠1
   el tile quedaba desplazado por la proyección iso y solo coincidía con terreno
   transitable hacia el oeste (el resto abortaba por terrain-check). Fix: `getX()/getY()`
   para la llamada; `getXA/getYA` solo para la detección de arrastre (<6px).

**Checklist de prueba**:
- [x] SP/MP: Shift+clic en el suelo en las 4 direcciones → teleport suave (aprobado).
- [x] Mapa M: clic izq. sin arrastrar → teleport al punto del mapa.
- [ ] Movimiento interrumpido por pared → aborta y deja al jugador donde está.
- [ ] Con vehículo: sale del coche antes de teleportar.

**Riesgo / Mitigación**: medio-alto. Movimiento por el sync normal (server el
autoritativo) → no forja paquetes, no toca `Core.debug`; riesgo residual de admin
humano al ver movimiento rápido.

**Commit**: `Safe Teleport v0.3.22: teleport suave con Shift+clic en mundo / clic en mapa M (fix zoom)`
**Snapshot**: `...v0.3.22_20260815_144351.dll` (mapa M) · `...v0.3.22_20260815_153556.dll`
(clic mundo) · `...v0.3.22_20260815_155851.dll` (fix zoom) · **Aprobado**: ✅ 2026-08-15

---

## Fase 6 — Extra Damage (cap 100)

**Objetivo**: amplificar el daño del arma en mano con un multiplicador, capado a
**100** para no disparar el anticheat del servidor (`daño ≤ 100`).

**Nuevas variables**:
- `bExtraDamage` (default `false`), `fExtraDamageMultiplier` (default `10`, rango 1–100)

**Métodos JNI** (verificados en `HandWeapon.java`):
- Getters: `getMaxDamage()F` :924, `getMinDamage()F` :1010, `getMaxRange()F` :961,
  `getMinRange()F` :1040, `getHitChance()I` :1543, `getCriticalDamageMultiplier()F` :2248, `getExtraDamage()F` :2196
- Setters: `setMaxDamage(F)V` :939, `setMinDamage(F)V` :1018, `setMaxRange(F)V` :973,
  `setMinRange(F)V` :1048, `setHitChance(I)V` :1547, `setCriticalDamageMultiplier(F)V` :2252, `setExtraDamage(F)V` :2200

**Archivos a tocar**:
- [ ] `esp_radar.hpp` — vars + declaración `ApplyExtraDamage(JNIEnv*)`
- [ ] `esp_radar.cpp` — implementación (guardar originales en `unordered_map<string,float[]>`; aplicar `min(base*mult, 100)`; transición OFF restaura — patrón `resetWeaponsStats` de EtherAPI)
- [ ] `hook_opengl.cpp` — llamada por frame
- [ ] `player.hpp` — checkbox + slider
- [ ] `config_store.hpp` — persistencia
- [ ] `version.hpp` — v0.3.21

**Checklist de prueba**:
- [ ] Daño con multiplicador 10x visiblemente mayor (pero ≤100).
- [ ] Con cap: un arma de daño base alto no supera 100.
- [ ] Apagar → stats del arma restauradas (verificar en tooltip del ítem).

**Riesgo / Mitigación**: medio (crítico). El server valida `daño ≤ 100` (memoria
§16) → el cap evita el kick. Mods con daño base alto no reciben boost (documentado).

**Commit**: `Extra Damage capped v0.3.21: multiplicador 1-100 con cap 100 (anti-kick)`
**Snapshot**: — · **Aprobado**: ⏳

---

## v0.3.27 — Always Headshot fijo al 100% (sin slider de probabilidad)

**Cambios**:
- Eliminado el RNG (`std::mt19937`/`uniform_int_distribution`) y la variable
  `fAlwaysHeadshotChance` del header, de `config_store.hpp` (carga+guardado) y del slider UI.
- El flag `isCriticalHit` ahora se fija **siempre** (`lastCrit = (jboolean)1`) en los bordes
  del swing (mantiene el fix anti-stutter, sin probabilidad por golpe).
- Always Hit y No Recoil **intactos** (capas distintas: precisión / stats de arma).

**Archivos**: `esp_radar.{hpp,cpp}`, `config_store.hpp`, `player.hpp`, `version.hpp`.

**Snapshot**: `KryptopzRelease.dll_v0.3.27_20260816_120324.dll`

**Test pendiente**: activar Always Headshot y confirmar que todo golpe es crítico
(retículo al máximo, daño doble, derribos). Recomendado usar con **Always Hit** para no
fallar la tirada de precisión.

**Documentación**: nueva nota del vault
[[Diferencia_Headshot_vs_AlwaysHit_vs_NoRecoil]] con la comparativa de los 3 cheats.

---

## v0.3.28 — No-Jam integrado en Unlimited Ammo

**Cambios**:
- El toggle **Unlimited Ammo** ahora también incluye el **no-jam**: el arma jammed
  siempre dispara y nunca se atasca (sin toggle nuevo).
- 2 writes por frame dentro de `ApplyUnlimitedAmmo` (bloque `if (isRanged)`):
  1. `setJamGunChance(0)` → corto-circuita `HandWeapon.checkJam()` antes del roll.
  2. `setJammed(false)` → desatasca un jam ya existente.
- Restauración OFF robusta (patrón NoRecoil `s_originals`): cachea el `jamGunChance`
  original por `getFullType()` y lo restaura al apagar / al cambiar de arma.

**Seguridad**: client-authoritative; el server no valida jam y `jamGunChance` no viaja
en `SyncHandWeaponFieldsPacket` → indetectable en MP.

**Archivos**: `esp_radar.cpp`, `player.hpp` (comentario), `version.hpp`.

**Snapshot**: `KryptopzRelease.dll_v0.3.28_20260816_223251.dll`

**Test pendiente**: con Unlimited Ammo ON disparar hasta que el arma se atasque → no hay
atasco y el disparo continúa; OFF restaura el jamGunChance original.

**Documentación**: nota del vault [[No_Jam_Integrado_UnlimitedAmmo_Kryptopz]].

---

## Bitácora de aprobaciones

| Fecha | Fase | Resultado | Snapshot | Commit |
|---|---|---|---|---|
| 2026-08-15 | 0 | ✅ Aprobado (base limpia) | — | `170a2be` |
| 2026-08-15 | 2 | ✅ Aprobado (No Recoil fix) | `...v0.3.21_20260815_125534.dll` | `8030bbc` |
| 2026-08-15 | 5 | ✅ Aprobado (Safe Teleport) | `...v0.3.22_20260815_155851.dll` | `25aa8b4` |

---

## Cambios futuros (propuestos, no empezados)

> Los cambios que se vayan proponiendo se agregan aquí como secciones numeradas,
> se implementan una a una y al aprobarse pasan a las fases completadas arriba.
