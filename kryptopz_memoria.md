# Kryptopz - Project Zomboid ESP/Radar (Memoria Técnica)

## Resumen del Proyecto
Kryptopz es una DLL desarrollada en C++ diseñada para inyectarse en **Project Zomboid**. Su objetivo principal es extraer información del estado del juego en tiempo real utilizando **JNI (Java Native Interface)** y mostrar un overlay gráfico (ESP/Radar) usando **OpenGL** e **ImGui**.

---

## 1. Problemas y Soluciones Clave

### El Problema del ClassLoader
Cuando la DLL se inyecta en el juego y llama a `AttachCurrentThread` o utiliza el hilo de renderizado de OpenGL para obtener el `JNIEnv`, el cargador de clases por defecto (System ClassLoader) **no tiene acceso a las clases del juego**. Esto causaba errores constantes de `java.lang.NoClassDefFoundError` al intentar usar `env->FindClass()` para clases como `zombie/characters/IsoPlayer`.

### La Solución: `FindClassSafe`
Se implementó un bypass en C++ (`FindClassSafe`) que obtiene el cargador de clases contextual del hilo actual de ejecución y lo utiliza para cargar las clases del juego dinámicamente.
```cpp
// Flujo simplificado de FindClassSafe:
java.lang.Thread.currentThread() -> getContextClassLoader() -> loadClass("zombie.characters.IsoPlayer")
```
Esto garantizó acceso total a la estructura interna del juego.

> 📌 Detalle técnico completo en el vault → `F:\memoria\memoria\JNI_ClassLoader_y_Extraccion_Entidades_PZ.md`

### Race de `ArrayList.get(i)` en el scan de zombies (v0.3.33)

Al unificar los toggles en `bShowAllPlayers` (v0.3.32), el scan `IDToPlayerMap` + HUD de jugadores volvió activo por defecto en `.cfg` migrados → más JNI por frame → la **race latente** del scan de `IsoCell.getZombieList()` (`ArrayList` vivo mutado por el juego entre el `size()` y el `get(i)`) dejó de ser académica y crasheaba (`java.lang.IndexOutOfBoundsException: index 51`, zombies). El `ArrayList.get(i)` con `i` fijo sobre un `count` capturado una sola vez pega cuando el juego borra/respawnea un zombie mid-scan.

- **Fix defensivo** en `esp_radar.cpp` (scan `getZombieList`): dentro del loop se **vuelve a leer `size()` cada iteración** y se **rompe** si `i >= liveCount` o si `ArrayList.get(i)` lanza/`checkException` captura → corta el scan en vez de seguir sobre índices inconsistentes.
- Nota técnica: un puro `IndexOutOfBoundsException` Java **no crashea el proceso JNI** (es recoverable vía `ExceptionCheck`/`ExceptionClear`). Si el proceso sigue cerrándose, el sitio real del crash está en un `hs_err_pid*.log` del JVM y hay que validar allí; el fix corrige la causa raíz del index-overflow en cualquier caso.
- El mismo patrón (live `ArrayList` + `size()` fijo + `get(j)`) existe en el items-scan (`getWorldObjects`/`getObjects` en grid squares), pero está throttled a 1Hz (colisión ~50x menos frecuente) y allí `checkException` ya captura.

> 📌 Nota del vault → [[Sistema_Personajes_Zombis]]

---

## 2. Extracción de Entidades (Zombies y Jugadores)

Para mostrar a las entidades en el radar, necesitamos extraer sus coordenadas X, Y, Z. Nos encontramos con que `IsoCell` (la clase que maneja la celda actual del mapa) distribuye a las entidades en distintas listas.

### Zombies (`IsoZombie`)
Los zombies cercanos se extraen de dos lugares principales para garantizar que no falte ninguno:
1. **`IsoCell.getZombieList()`**: Una lista de tipo `ArrayList` que contiene los zombies activos más inmediatos.
2. **`GameClient.IDToZombieMap`**: Un mapa global (`TShortObjectHashMap`) gestionado por el cliente de red que contiene zombies remotos o sincronizados por el servidor.

### Jugadores (`IsoPlayer`)
Inicialmente se intentó buscar a los jugadores en `IsoCell.getPlayers()` o `IsoCell.getRemotePlayers()`, pero estas funciones no existen o fueron removidas (`NoSuchMethodError`). 
**La solución** fue recurrir al gestor de red:
- **`GameClient.IDToPlayerMap`**: Es un `HashMap<Short, IsoPlayer>` que contiene absolutamente a todos los jugadores conectados al servidor (excluyendo el `IsoPlayer.getInstance()` local que representa al usuario).

### Cell Objects (`IsoCell.getObjectList()`)
El juego mantiene un `Set` de objetos móviles (`IsoMovingObject`). Esta lista incluye vehículos, cadáveres, ítems con físicas, zombies y jugadores. Esta lista se utiliza como respaldo o para escanear entidades genéricas en la celda.

---

## 3. Próximos Pasos y Posibles Funcionalidades
Dado que ahora el entorno JNI es completamente estable y podemos acceder a cualquier clase, se abren las puertas para:
1. **Identificar tipos de objetos**: Extraer el nombre de la clase de los objetos en `getObjectList()` para dibujar armas, vehículos o botín importante en el mapa.
2. **Estado de las Entidades**: Leer la salud de los zombies/jugadores, inventarios, o si están apuntando un arma.
3. **Mejoras del Radar**: Ajustar el zoom, rotación y colores según la distancia o agresividad de la entidad.

---

## 4. Sistema de Versiones de DLL (v0.3.0+)

Para no perder builds anteriores cuando se implementan cambios que puedan romper funcionalidad, el proyecto genera un **snapshot automático** de cada DLL compilada.

### Mecanismo
- **Post-Build Event** en `Kryptopz.vcxproj` que ejecuta `Client\archive_dll.bat`.
- Cada build de Release copia la DLL actual a `Build\Release\archive\KryptopzRelease_v{version}_{timestamp}.dll`.
- El nombre fijo `KryptopzRelease.dll` se mantiene para que el **Injector** siga funcionando sin cambios.

### Restaurar una versión anterior
```powershell
# Inyectar una versión archivada específica
Injector.exe "Build\Release\archive\KryptopzRelease_v0.2.0_20260808_155533.dll"
```

### Número de versión en el menú
- `Client/src/sdk/version.hpp` define `KRYPTOPZ_VERSION_STRING`.
- El menú principal muestra la versión actual automáticamente ("Kryptopz v0.3.0").

---

## 5. Cheat "Always Headshot" (v0.3.0+, crítico siempre 100% desde v0.3.27)

Toggle en el menú **Player** que fuerza `IsoPlayer.setCriticalHit(true)` vía JNI cada 50ms en `ESPRadar::Update`. **Desde v0.3.27 el crítico es siempre 100%** (se eliminó el slider de probabilidad):

- **v0.3.0–v0.3.26**: había **slider "Headshot Chance"** (`fAlwaysHeadshotChance`, 0–100%) que controlaba la probabilidad de crítico, con roll `std::mt19937` + `uniform_int_distribution(0,99)`.
- **v0.3.27**: `fAlwaysHeadshotChance` **eliminada** (header, `config_store.hpp` carga+guardado y UI) y el RNG quitado → `lastCrit = (jboolean)1` fijo. El `.cfg` viejo con esa clave se ignora.
- **Probabilidad por golpe (fix stutter)**: escribir `setCriticalHit` cada 50ms durante el swing hacía "parpadear" el flag y el juego lee `isCriticalHit` varias veces por golpe (velocidad de combate ×1.1 CombatManager:3384, derribo IsoPlayer:4139/4142, closeKill CombatManager:878, paquete CombatManager:1218) → la animación del golpe se reiniciaba (se veía como "varios golpes"). Ahora el flag solo se escribe en los bordes del swing usando `isPerformingAttackAnimation()` (sig `()Z`): en idle se aplica, al iniciar el swing se reaplica una vez, y **durante el swing no se escribe**.
- Se persiste en el `.cfg` (`bAlwaysHeadshot`).

### Efectos
1. Golpes **críticos siempre** (daño ×2 por defecto).
2. **1/3 de probabilidad de headshot** en zombis (`IsoZombie.Hit`: `isCriticalHit && Rand.NextBool(3)`), más ~1/7 base siempre.
3. Headshot real resultante ≈ `100% × 33% + 14%` ≈ **47%**.
4. Detalles completos en `f:\memoria\memoria\Mecanica_Headshot_Zombie_PZ.md`.

> 📌 Nota del vault → [[Mecanica_Headshot_Zombie_PZ]]

> 📌 **Comparativa de los 3 cheats de combate (Headshot / Always Hit / No Recoil)** → [[Diferencia_Headshot_vs_AlwaysHit_vs_NoRecoil]]

---

## 6. Coordenadas de Jugadores del Mapa (v0.3.0)

Nueva sección **"Map Players (WorldMapRemotePlayers)"** en el HUD que muestra todos los jugadores conocidos por el mapa (fuente: `WorldMapRemotePlayers.instance.getPlayers()`) con sus coordenadas X/Y, sin límite de distancia del radar.

### Fuente alternativa sin filtro de facción (v0.3.14)

Checkbox **"Show Map Players ALL (sin faccion)"** (`ESPRadar::bShowMapPlayersAll`, default `false`, persistido) en `render.hpp` (Visuals & Radar, DevMode).

**Problema**: "Map Players (WorldMap)" solo mostraba la facción propia porque el servidor **nunca envía** posiciones al WorldMap de jugadores fuera de tu facción/safehouse (server option `MapRemotePlayerVisibility`, GameServer.java:3349-3384). No hay bypass cliente para esa fuente.

**Solución**: fuente alternativa **`GameClient.IDToPlayerMap`** — el sync estándar de MP que NO pasa por `mapRemotePlayerVisibility`:
- `ConnectedPacket.java:205` mete a todo conectado al mapa (sin mirar facción); `PlayerPacket.java:93` actualiza posiciones vía sync normal.
- Reutiliza el bloque JNI de "Nearby Players" (`IDToPlayerMap.values().toArray()`), pero recoge en `g_MapPlayers` a **todos** los jugadores **sin** el filtro `dist <= fESPMaxDistance`.
- Getters nuevos: `getOnlineID()S`, `isInvisible()Z`, `isDisguised()Z`; `CallShortMethod` vía `env->functions->`.
- Con el toggle ON se saltea el bloque `WorldMapRemotePlayers` (para no pisar `g_MapPlayers` con datos censurados); el título del HUD cambia a `Map Players (AllConnected)`.
- Solo lectura de datos del cliente → cero detección automática.

### Show All On Map (vana el mapa M, v0.3.18)

Checkbox **"Show All On Map (mapa M)"** (`ESPRadar::bShowAllOnMap`, default `false`, persistido) en Visuals & Radar (DevMode): hace que el **mapa vanilla del juego (tecla M, `UIWorldMap`)** dibuje a TODOS los conectados (sin censura de facción ni distancia) reutilizando la proyección/render nativos del mapa.

- `ApplyWorldMapAllPlayers(JNIEnv*)` por frame en `hkWglSwapBuffers` (patrón Vision360/MaxZoom) inyecta cada jugador de `g_MapPlayers` (fuente `IDToPlayerMap`) en `WorldMapRemotePlayers.instance` vía `getOrCreatePlayerByID` + `setFullData(0, name, "", "", "", 0, x, y, invisible=false, disguised, seesInvisiblePlayers=true)`; si ya tiene `hasFullData()` solo refresca con `setPosition(x,y)`.
- **⚠️ Fix v0.3.18 (bug firma JNI)**: `setFullData` estaba resuelto con firma errónea `(SS...)` (dos shorts) → `GetMethodID` lanzaba `NoSuchMethodError` → `s_setFullDataMethod=nullptr` → los inyectados quedaban con `hasFullData=false` → `UIWorldMap.shouldShowRemotePlayer` los descartaba → **solo se veían los de tu facción**. Firma real: `(SLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;IFFZZZ)V` (un solo `S` short). Corregida en esp_radar.cpp:1751, snapshot `KryptopzRelease.dll_v0.3.18_20260814_160641.dll`.
- Fuerza `ServerOptions.instance.mapRemotePlayerVisibility.setValue(4)` (ALL) en la copia **cliente** → `shouldShowRemotePlayer` pasa con `cansee=true`; el server usa su propia opción (no se altera nada en red).
- Gate de escaneo ampliado: `g_MapPlayers` se llena sin filtro también con `bShowAllOnMap`; el bloque censurado `WorldMapRemotePlayers` se saltea si cualquiera de los dos está ON.
- Cleanup: rastrea IDs inyectados; en OFF remueve con `removePlayerByID` y restaura el valor original de `mapRemotePlayerVisibility`. 100% client-side, cero paquetes, sin `Core.debug`.

### Cache persistente + forzar capas del mapa M (v0.3.19)

Fix para **server ajeno** (no se puede cambiar `MapRemotePlayerVisibility`; queda NONE → ni tu facción llega al mapa). Síntomas reportados: HUD mostraba jugadores ~5s al entrar y luego los perdía; mapa M nunca dibujaba nada.

**Causas raíz**: (1) `timeoutRemotePlayers()` purga a los 5s de `WorldMapRemotePlayers.instance`/`positions`/**`IDToPlayerMap`** a los que no reciben sync MP (relevance filter PlayerPacket.java:179-185); la entrada breve al conectar viene solo de `ConnectedPacket` (posición inicial congelada). (2) **Gate de render**: `UIWorldMap.renderRemotePlayers()` exige `renderer.getBoolean("Players")` **y** `"RemotePlayers"`, ambos default **false** (WorldMapRenderer.java:150-153) → aunque se inyecte data, no se dibuja.

**Solución (2 piezas)**:
- **Cache C++** `g_MapPlayerCache` (`unordered_map<short, MapPlayerCacheEntry>`) con `lastSeen` + TTL configurable (`fMapPlayersCacheTTL`, default 300s, slider DevMode). Se refresca **siempre** en el scan `IDToPlayerMap`; evicción TTL al inicio de `Update()`; `ApplyWorldMapAllPlayers` y el HUD ahora hacen snapshot del cache (no de `g_MapPlayers`) → los dots sobreviven a la purga de 5s y el HUD deja de parpadear.
- **`ApplyWorldMapLayers(JNIEnv*)`** (hook por frame en `hkWglSwapBuffers`): localiza el mapa M activo iterando `UIManager.getUI()` (`IsInstanceOf(UIWorldMap)`) + fallback `MainScreenState.instance.worldMap`, y fuerza `setBoolean("Players"/"RemotePlayers"/"PlayerNames", true)` vía `getAPIv1()`; en OFF restaura false.

Riesgo residual aceptado: no-facción lejanos quedan con la posición congelada del último sync (imposible client-side recibir updates del server ajeno); TTL evita fantasmas. Snapshot `KryptopzRelease.dll_v0.3.19_20260814_170135.dll`. Test pendiente: activar toggle y confirmar que el mapa M muestra a todos + sobreviven a los 5s.

### Refresco de posiciones de lejanos vía VoiceManagerData/SyncRadioData (v0.3.20)

**Problema v0.3.19**: los no-facción lejanos quedaban con la posición congelada (solo snapshot inicial de `ConnectedPacket`). **Mecanismo encontrado**: el sistema de **radio/VOIP** difunde la posición de cada jugador a TODOS sin censura.

- **Emisor**: `VoiceManager.UpdateChannelsRoaming()` cada **3010ms** (GameClient.java:195/430); la entrada 0 del `radioData` es SIEMPRE la propia posición (VoiceManager.java:833).
- **Server**: `receiveSyncRadioData` reenvía el paquete a todos los conectados sin filtro de facción/relevancia (GameServer.java:3240-3249), anteponiendo `onlineId`.
- **Receptor**: `receiveSyncRadioData` guarda en `VoiceManagerData.data[onlineId].radioData` (GameClient.java:1407). Sin gates de `voiceEnable`.
- **C++**: `ApplyRadioPositions(JNIEnv*)` (esp_radar.cpp, patrón ApplyVision360, cache global refs) lee `VoiceManagerData.data` (índice = onlineId), toma `radioData.get(0)` (entrada 0 = posición del emisor, campos `x`/`y` `S`), excluye el jugador local y refresca `g_MapPlayerCache` (x/y + `lastSeen`). Se llama desde `Update()`.
- **TTL default 300 → 30s**: con refresco cada ~3s basta para purgar desconectados sin riesgo.
- Toggle **"Refresco Radio (~3s)"** (`bRefreshViaRadio`, default `true`, persistido) en Visuals & Radar (DevMode).
- **Limitaciones**: precisión de tile (shorts), solo 2D. **Seguridad**: solo lectura de una lista que el cliente ya recibe → indetectable.
- Snapshot `KryptopzRelease.dll_v0.3.20_20260814_183800.dll`. Test pendiente: jugador lejano moviéndose debe refrescarse en mapa M/HUD cada ~3s.

### Unificación de toggles de jugadores — `bShowAllPlayers` (v0.3.32)

Los **3 toggles de jugadores** (v0.3.14 + v0.3.18 + v0.3.31) se consolidaron en **un solo checkbox "Show All Players (Mapa M + HUD)"** (`ESPRadar::bShowAllPlayers`, default `false`, persistido) en Visuals & Radar (`render.hpp`, sección normal, **sin** gate de DevMode):

- **Eliminados**: `bShowWorldMapPlayersList`, `bShowMapPlayersAll` y `bShowAllOnMap` (3 toggles separados y semántica confusa). El archivo `.cfg` viejo con esas claves se ignora (no migra).
- **Eliminado `g_MapPlayers`** (`vector<WorldMapPlayerData>` del scan): la única fuente era `IDToPlayerMap` y ahora el HUD y el mapa M leen directo del **cache persistente `g_MapPlayerCache`** (con `lastSeen`, TTL `fMapPlayersCacheTTL`) que sobrevive a la purga de 5s del juego y se refresca vía `ApplyRadioPositions` (~3s). Se eliminó también el bloque censurado `WorldMapRemotePlayers` del `Update()` y el gate de escaneo `bShowMapPlayersAll || bShowAllOnMap`.
- **HUD**: la lista muestra la fuente AllConnected (`Player #<oid>` / nombre resuelto, sin `onlineID==0` fantasma) siempre que `bShowAllPlayers`; el dedupe contra "Nearby Players" por nombre se conserva.
- **Mapa M**: `ApplyWorldMapAllPlayers` y `ApplyWorldMapLayers` usan `bShowAllPlayers` como gate (early-exit + `jboolean want` + `s_wasOn` para transición OFF con cleanup).

> 📌 Detalle técnico completo en el vault → [[Debug_Coordenadas_Jugadores_WorldMap]]

---

## 7. Cheats Mantenidos en `ESPRadar::Update()` (v0.3.0+)

Ciertos cheats no dependen de un único clic: se **mantienen forzados** cada 50ms dentro de `ESPRadar::Update()` (esp_radar.cpp) mientras el toggle esté activo, lo que los hace resistentes a que el juego/anti-cheat los resetee.

| Toggle (menú Player) | Variable | Implementación en `Update()` | Línea |
|---|---|---|---|
| **Unlimited Carry** | `bUnlimitedCarry` | `IsoPlayer.setMaxWeight(999999)` + `ItemContainer.setCapacity(999999)` | esp_radar.cpp:182-204 |
| **God Mode** | `bGodMode` | `SetCheatDirect("GOD_MODE", true)` (EnumSet bypass) | esp_radar.cpp:207-209 |
| **Health Cheat** | `bHealthCheat` | `SetCheatDirect("HEALTH", true)` (EnumSet bypass) | esp_radar.cpp:210-212 |
| **Always Headshot** | `bAlwaysHeadshot` | `IsoPlayer.setCriticalHit(true)` | esp_radar.cpp:215-221 |

> Nota: en la UI, los toggles de God Mode / Health Cheat siguen grisados (`ImGui::BeginDisabled`), pero su lógica JNI ya está implementada y mantenida en el Update loop.

---

## 8. Escaneo de Ítems (pestaña Items)

El escaneo de ítems/ESP vive en la pestaña **"Items"** (`Client/src/gui/windows/items.hpp`), con filtros por categoría (`Melee`, `Firearms`, `Ammo`, `Food`, `Medical`, `Literature`, `Clothing`, `Other`) que mapean a `bFilterMelee`, `bFilterFirearms`, etc. en `esp_radar.hpp`. La lectura de ítems del suelo se hace iterando los `IsoGridSquare` alrededor del jugador (ver `valkur_memoria.md` §5).

---

## 9. Instrucciones de Compilación (MSBuild)

Para compilar la DLL del cliente o la solución completa de manera sencilla (ya sea mediante terminal o por un asistente de IA):

### 1. Ubicación de MSBuild
Ruta común de MSBuild en este sistema:
`C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe`

### 2. Comando para compilar únicamente la DLL (`Client`)
```powershell
& 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe' Client\Kryptopz.vcxproj /p:Configuration=Release /p:Platform=x64
```

### 3. Comando para compilar la solución completa (DLL + Injector)
```powershell
& 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe' Kryptopz.sln /p:Configuration=Release /p:Platform=x64
```

### 4. Salida de Compilación
- **DLL:** `Build\Release\KryptopzRelease.dll`
- **Injector:** `Build\Release\InjectorRelease.exe` (misma carpeta que la DLL, obligatorio: el Injector carga la DLL desde su propio directorio)

---

## 10. Proyección Mundo→Pantalla del ESP (v0.3.0+, fix zoom)

Las cajas ESP (zombies/items/players) se desalineaban al hacer zoom con la rueda del ratón. **Causa**: el código viejo anclaba las cajas a `screenCenter` (asumía jugador en el centro) y multiplicaba por `Core.getZoom` en vez de dividir.

**Fórmula correcta** (derivada del source descompilado en `valkur_source/zombie/`):

```
wx = (ex - ey) * 64.0f - g_CameraOffX          // 64 = 32 * tileScale(2)
wy = (ex + ey) * 32.0f - (ez - screenZ) * 192.0f - g_CameraOffY
winX = wx / fZoomFactor * fESPScreenScale
winY = wy / fZoomFactor * fESPScreenScale
```

- `g_CameraOffX/Y` se capturan en `ESPRadar::Update()` desde `IsoCamera.getOffX()/getOffY()` (estáticos, sig `()F`). Usar `env->functions->CallStaticFloatMethod` (el jni.h local no tiene el wrapper).
- `fESPScreenScale` = slider **"ESP Calibrate"** (0.5–2.0) en Player → Visuals & Radar, para calibrar en vivo (se espera 1.0).
- Key: `AimingReticle.getX() = getXA() * Core.getZoom` → window px = world px ÷ zoom.
- Detalles completos en el vault: `Proyeccion_ESP_Camara_PZ.md`.
- Fuente descompilada del juego disponible en `valkur_source/zombie/`.

---

## 11. Config Persistente y Modo Desarrollador (v0.3.0+)

### Configuración persistente (`config_store.hpp`)
Nuevo header `Client/src/sdk/config_store.hpp` que guarda la configuración en **`kryptopz_config.cfg`** junto al DLL (patrón `GetModuleHandleExA` como la licencia, formato `key=value`).

- **`KryptopzConfig::Load()`** se llama en `OnProcessAttach` (tras la licencia).
- **`KryptopzConfig::Save()`** se llama en `OnProcessDetach`.
- Persiste: toggles de ítems + filtros, cheats (`bUnlimitedCarry`, `bGodMode`, `bHealthCheat`, `bAlwaysHeadshot`), visuales (radar/ESP/distancias/opacidad/calibrate) y el HUD.
- `Load()` solo sobreescribe claves presentes → tolerante a archivos incompletos/corruptos.

### Defaults cambiados
- `bEnableItems = false` → **Item ESP apagado por defecto** (antes `true`).
- `bEnableHUDOverlay = false` → HUD de debug oculto por defecto.
- Ambos se recuerdan en el `.cfg` entre sesiones.

### Modo Desarrollador (`g_DevMode`)
- Variable `ESPRadar::g_DevMode` (en `esp_radar.hpp`), por defecto `false`.
- **Combo secreto `Ctrl + Shift + F9`** en `WndProc` (hooks.cpp) lo alterna; al activarlo fuerza `bEnableHUDOverlay = true`.
- **Efectos**:
  1. `RenderOverlay()` (esp_radar.cpp) solo dibuja el HUD si `g_DevMode && bEnableHUDOverlay`.
   2. Los checkboxes HUD/debug (`Enable HUD Overlay`, `Show Local Coords`, `Show JNI Debug`) en `render.hpp` solo se muestran con `g_DevMode`. Los toggles de jugadores (`Show Nearby Players`, `Show All Players (Mapa M + HUD)`, `Show Nearby Zombies`) y sus sub-controles (`Refresco Radio`, `Cache TTL`) están en la sección normal de Visuals & Radar, visibles siempre que el menú esté abierto (no requieren DevMode).
  3. `RenderDebugWindow()` (gui.cpp) se renderiza cuando `g_DevMode` está activo (resucita el flag muerto `DebugWindow`).
- `g_DevMode` también se persiste en el `.cfg` (sección `[Developer]`).

> 📌 Detalle técnico completo en el vault → [[Config_Persistente_y_Modo_Desarrollador_Kryptopz]]

---

## 12. Ventana Flotante "Nearby Items" (v0.3.0+)

Checkbox **"Nearby Items (Floating)"** en la pestaña **Items** (`items.hpp`) → `ESPRadar::bShowItemsWindow`.

### Comportamiento
- Muestra una **ventana flotante transparente/hueca** (`ImGuiWindowFlags_NoBackground | NoDecoration | AlwaysAutoResize | NoFocusOnAppearing | NoNav`) anclada arriba-derecha (arrastrable), renderizada siempre que la DLL esté activa (se llama en `Menu::Render()` tras `RenderOverlay()`, independiente de `bShowMenu`).
- Lista los ítems cercanos como texto `- <nombre> (<dist>)m` en una **tabla de 2 columnas** (`ImGui::BeginTable`) para no ser voluminosa, leyendo `g_ContainerItems` (con mutex).
- **Respeta los checkboxes de categoría**: el escaneo ya filtra con `IsCategoryEnabled()` (esp_radar.cpp:953) antes de llenar `g_ContainerItems`, así que la ventana muestra exactamente lo tildado (Ammo, Food, Melee, Firearm, etc.). La actualización al cambiar un filtro se refleja en el siguiente ciclo (escaneo 1 vez/seg).
- El escaneo se activa si `bEnableItems || bShowItemsWindow` (esp_radar.cpp:752) → la ventana funciona aunque las cajas ESP estén apagadas.
- `bShowItemsWindow` se persiste en el `.cfg`.

### Click-through con grip de arrastre (v0.3.0+, fix "no puedo hacer clic al juego")
La ventana vieja capturaba el ratón en **todo** su área → `io.WantCaptureMouse` se activaba al pasar/clic sobre ella → `hooks.cpp:88-93` bloqueaba los clics hacia el juego (no podías atacar/caminar si la lista era grande). Solución con el mismo patrón del radar (`SetWindowHitTestHole`, esp_radar.cpp:1376):

- **Hit-test hole en modo compacto**: `SetWindowHitTestHole()` (esp_radar.cpp:1861-1866) cubre el cuerpo (la lista) → clics y scroll pasan al juego; `WantCaptureMouse` deja de activarse ahí.
- **Grip de arrastre (cuadrito "≡")**: pequeño rectángulo ~`gripSize` (16px) en la esquina superior izquierda con 3 líneas (`AddRectFilled` + `AddLine`), dibujado con `InvisibleButton`:
  - **Arrastrar**: `IsItemActive() && IsMouseDragging()` → `SetWindowPos(win->Pos + MouseDelta)` (esp_radar.cpp:1890-1894).
  - **Doble clic** (`IsItemHovered() && IsMouseDoubleClicked`): alterna `bItemsWindowExpanded` (lista compacta ↔ completa). Fix v0.3.2: el doble clic NO se anida dentro del `if (InvisibleButton(...))` porque `InvisibleButton` retorna `true` en el frame del *release*, mientras que `IsMouseDoubleClicked` solo es `true` en el frame del *press* del 2º clic.
- **Maximizar/Restaurar** (`bItemsWindowExpanded`, default `false`):
  - **Compacto**: primeros **8** items + aviso `+N mas (doble clic en el grip para expandir)`.
  - **Expandido**: todos los items con scroll interno — se quitan `NoScrollbar/NoScrollWithMouse` y se aplica `SetNextWindowSizeConstraints` (máx. 50% ancho / 80% alto del viewport) para que el scroll funcione; en este modo **no** se aplica el hole (necesitas scroll sobre la lista).
- `bItemsWindowExpanded` se persiste en el `.cfg`.

### Item Filter por categoría (v0.3.4)
Sección **"Item Filter por Categoria"** en la pestaña Items (`items.hpp`): el whitelist ahora es **por categoría**, no global.

- `ESPRadar::g_CategoryWhitelist` = `unordered_map<string, vector<string>>` (clave = categoría canónica: `Melee`, `Firearm`, `Ammo`, `Food`, `FirstAid`, `Literature`, `Clothing`, `Other`).
- `NormalizeCategory(cat)` (esp_radar.hpp) normaliza la categoría del juego a las 8 canónicas (todo lo desconocido → `Other`); `IsCategoryEnabled()` lo reutiliza.
- `IsItemWhitelisted(category, fullType, name)`: categoría vacía, sin entrada en el map o lista vacía → **mostrar todo de esa categoría**. Con patrones → debe matchear al menos uno (case-insensitive, contra `fullType`+nombre).
- Aplica a la **ventana Nearby Items** **y** a las **cajas ESP** del suelo (filtra en el escaneo, una sola vez, en ambos bloques: suelo y contenedores).
- Se añadió `getFullType()` al escaneo (esp_radar.cpp) guardándolo en `TargetEntity.fullType` y `ContainerItemData.fullType`.
- **UI (items.hpp)**: categorías en **2 columnas** (4 filas); editor con **combo selector de categorías activas** (solo las de toggle ON) + input "Agregar"/"Limpiar"/`x` por patrón. Todo el contenido en `BeginChild("##ItemsChild", {280,250}, AlwaysVerticalScrollbar)` → el selector ya no se corta al activar "Enable Item ESP".
- **No requiere enumerar el catálogo**: se puede obtener todo el catálogo del juego vía `ScriptManager.instance.getAllItems()` (`zombie/scripting/objects/Item.getFullName()` = `Base.CarpentryBook1`), pero el whitelist por substring no lo necesita.
- `ItemWhitelist_<Cat>=pat1;pat2;...` se persiste en el `.cfg`. La clave vieja `ItemWhitelist=` (global, v0.3.3) se ignora en carga (no migra).

### Archivos
- `esp_radar.hpp`: `g_CategoryWhitelist` + `NormalizeCategory` + helper `IsItemWhitelisted` + declaración `RenderItemsWindow()`.
- `esp_radar.cpp`: gate del escaneo + captura `getFullType` + filtro whitelist por categoría + implementación `RenderItemsWindow()` (hole + grip + expandir/colapsar).
- `items.hpp`: categorías 2 col + combo editor por categoría + child con scroll.
- `menu.cpp`: llamada en `Menu::Render()`.
- `config_store.hpp`: persistencia `ItemWhitelist_<Cat>`.

---

## 13. Barra de Vida en el ESP (v0.3.1)

Checkbox **"ESP Health"** en la sección Visuals de **Player** (`player.hpp`) → `ESPRadar::bESPShowHealth` (default `true`).

### Lectura (JNI)
- `getHealth()` existe en `IsoGameCharacter` (heredado por `IsoZombie` e `IsoPlayer`), firma `()F` (fuente: `zombie/characters/IsoGameCharacter.java:3581`).
- Se añadió `zGetHealth`/`pGetHealth` en los **4 bloques de escaneo** de `esp_radar.cpp` (zombieList, objectList `Set`, `IDToZombieMap`, `IDToPlayerMap`), obteniendo el methodID una sola vez fuera del loop y guardando el resultado en `ent.health` (`TargetEntity.health` ya existía pero estaba sin usar).

### Renderizado
- En `RenderESP()` (esp_radar.cpp), bajo cada caja (arriba, `boxMin.y - 5`), se dibuja una **barra de 3px** rojo→verde (`ImColor::HSV(ratio*0.33, 0.85, 0.95)`) con fondo oscuro, solo si `bESPShowHealth && !ent.isItem`.

### Normalización (las escalas difieren)
| Entidad | Escala de `getHealth()` | Fórmula |
|---|---|---|
| **Player** | 0–100 (confirmado: `ParameterPlayerHealth.java:18`) | `health / 100` |
| **Zombie** | 0.5–3.8 según toughness (`IsoZombie.java:4501-4514`) | `health / fZombieMaxHealth` |

- **Slider "Zombie Max HP"** (`fZombieMaxHealth`, default `3.8`, rango 1–10) en la sección ESP de `player.hpp`. No existe `getMaxHealth()` en las clases de personaje.
- Ambos se persisten en el `.cfg` (`bESPShowHealth`, `fZombieMaxHealth`).

### Archivos
- `esp_radar.hpp`: `fZombieMaxHealth` junto a `bESPShowHealth`.
- `esp_radar.cpp`: `GetMethodID("getHealth")` + `CallFloatMethod` en los 4 loops de escaneo; barra en `RenderESP()`.
- `player.hpp`: checkbox "ESP Health" + slider "Zombie Max HP".
- `config_store.hpp`: persistencia.

> 📌 Detalle técnico completo en el vault → [[ESP_Barra_Vida_Kryptopz]]

---
*Documento actualizado tras añadir la barra de vida del ESP (zombies + players).*

---
*Documento actualizado tras la implementación de config persistente y modo desarrollador.*

---

## 14. Vision 360 (v0.3.0+)

Checkbox **"Vision 360"** en la sección Player (`player.hpp`) → `ESPRadar::bVision360` (default `false`). Fuerza el cono de visión del jugador local a **360°** (visión circular completa), sin convertir el juego en wallhack: las paredes siguen ocultando lo que hay detrás (la oclusión por objetos se mantiene en `VisibilityPolygon2.calculateVisibilityPolygonNew`).

### Cómo funciona (palanca sobre `wornItemsVisionModifier`)
- El cono se calcula en `LightingJNI.calculateVisionCone()` (LightingJNI.java:496): base 144° a pie / 324° en vehículo, con reducciones (fatiga, borrachera, pánico, oscuridad, interior), clamp intermedio [18,180], bonos de traits, luego `cone *= getWornItemsVisionMultiplier()` (línea 562) y clamp final **[18, 360]** (línea 563).
- `getWornItemsVisionMultiplier() = 1.0 / getWornItemsVisionModifier()` (IsoGameCharacter.java:15862). El campo `wornItemsVisionModifier` (privado, línea 710, default 1.0) **solo se recalcula** en `updateWornItemsVisionModifier()` (15831), invocado únicamente desde `OnClothingUpdated()` (16191) → el juego casi nunca lo resetea.
- **No existe setter público** → se escribe el campo con `SetFloatField` (JNI accede a campos privados). Con valor `0.001f` el multiplicador es ~1000 y cualquier cono (mínimo 18) → 18×1000 → clamp a 360.

### Implementación (Opción B: hook en el hilo Java)
- `ApplyVision360(JNIEnv*)` en `esp_radar.cpp` se llama **cada frame** desde `hkWglSwapBuffers` (hook_opengl.cpp), que corre en el hilo principal Java de render (LWJGL) → robusto aunque el juego resetee el campo.
- Cachea `jclass`/`jfieldID`/`jmethodID` como **global refs** (`s_isoPlayerClass`, `s_isoGameCharClass`, `s_visionField`, etc.) para no hacer `FindClass` cada frame.
- **Early-exit**: si `bVision360 == false` y nunca estuvo activo, no hace JNI (sin overhead por frame).
- **Transición OFF**: si estuvo activo y se desactiva, llama `updateWornItemsVisionModifier()` una vez para restaurar el valor real según la ropa equipada (evita que la visión 360 quede "pegada").
- Se persiste en el `.cfg` (`bVision360`).

### Efectos secundarios (inherentes a la palanca)
El campo también lo lee el jugador local en:
- `CombatManager.java:2814` (penalidad de precisión de armas de fuego, `firearmHeadGearEffect`) → con 0.001 la precisión de fuego sube muchísimo (bonus).
- `IsoPlayer.java:8758-8762` (heurística de luz/linterna nocturna) → umbral cambia, impacto menor.
- Los zombies usan su **propio** modificador (`this.getWornItemsVisionModifier()`), no el del jugador → **no afectados**.

### Archivos
- `esp_radar.hpp`: flag `bVision360` + declaración `ApplyVision360(JNIEnv*)`.
- `esp_radar.cpp`: implementación `ApplyVision360()` (cache global refs + transición ON/OFF).
- `hook_opengl.cpp`: llamada por frame en `hkWglSwapBuffers` (obtiene `JNIEnv` vía `pJVM->GetEnv`/`AttachCurrentThread`).
- `player.hpp`: checkbox "Vision 360".
- `config_store.hpp`: persistencia.

> 📌 Detalle técnico completo en el vault → [[Vision_360_PZ]]

---

## 15. Radar Isométrico y Brújula en Pantalla (v0.3.0+)

Dos toggles en la sección **Visuals & Radar** de **Player** (`player.hpp`) para poder dar instrucciones de dirección a compañeros ("están al norte"):

- **"Radar Isometrico"** → `ESPRadar::bRadarIsometric` (default `false`).
- **"Brujula en Pantalla"** → `ESPRadar::bScreenCompass` (default `false`).

Ambos se persisten en el `.cfg`.

### Contexto
El radar viejo era **top-down** (`rx = dx·scale`, `ry = dy·scale` → norte = arriba), pero el juego usa proyección **isométrica**: `+X` = este, `+Y` = sur (norte = `-Y`), y en pantalla el norte cae **arriba-derecha** (diagonal ~45°). La cámara de PZ **no rota** (solo zoom), así que la relación mundo↔pantalla es fija.

### Radar Isométrico (`RenderRadar`)
- Mapeo de entidades con la misma proyección del juego:
  ```
  rx = (dx - dy) * fRadarScale;
  ry = (dx + dy) * (fRadarScale * 0.5f);   // proporcion 2:1 del juego
  ```
- El crosshair central **no** usa diagonales a 45°: los ejes pasan por las etiquetas de la brújula usando las direcciones iso `kX=0.894, kY=0.447` (eje E-O por `(±kX,±kY)`, eje N-S por `(±kX,∓kY)`).
- Brújula N/E/S/O dibujada en el borde del círculo en sus posiciones iso: N = `(0.894r, -0.447r)`, E = `(0.894r, 0.447r)`, S = `(-0.894r, 0.447r)`, O = `(-0.894r, -0.447r)`. Con el toggle apagado se conserva el comportamiento original (norte arriba).

### Regla de distancia en metros (`RenderRadar`)
- Ticks graduados en **los 4 cuadrantes** (ambos sentidos de cada eje): horizontal/vertical en top-down, los dos ejes diagonales en iso.
- **Sin etiquetas por tick**: para no contaminar el radar, los ticks son solo líneas.
- **Texto único con el valor del tick**: `"1 tick = %dm"` (p.ej. `"1 tick = 5m"`) **anclado a la etiqueta N** de la brújula, desplazado ~24px hacia el centro con fondo oscuro redondeado (`AddRectFilled`). Se actualiza solo al cambiar "Radar Zoom" (depende de `paso`).
- Conversión: `px = t * fRadarScale` → la marca a `t·scale` px del centro representa `t` tiles (≈ `t` metros en PZ).
- **Paso adaptativo**: `paso = 5; while (paso·scale < 14px) paso *= 2` (evita amontonamiento a zoom bajo). Los ticks llegan hasta `radius - 20`.
- Los ticks iso son perpendiculares a cada eje diagonal (`perp = (±kY, ±kX)`), no horizontales/verticales.

### Brújula en Pantalla (`RenderScreenCompass`, función nueva)
- Proyecta los 4 puntos cardinales alrededor del jugador local (D ≈ 10 tiles) con la **misma fórmula del ESP** (`RenderESP`, esp_radar.cpp):
  ```
  wx = ((px+dx) - (py+dy)) * 64 - g_CameraOffX;
  wy = ((px+dx) + (py+dy)) * 32 - (ez - pz) * 192 - g_CameraOffY;
  pos = ImVec2(wx * invZoom, wy * invZoom);   // invZoom = (1/fZoomFactor) * fESPScreenScale
  ```
- Dibuja etiquetas N/E/S/O (fondo circular + borde + texto) **ancladas al mundo** en el draw list de fondo. Se llama desde `Menu::Render()` (menu.cpp) tras `RenderESP()`, solo si `bScreenCompass` y `localPosCopy.valid`.

### Grip "≡" y colapso (v0.3.2)
- El radar **no tiene barra de títulos** (`ImGuiWindowFlags_NoTitleBar`). Un **grip "≡"** en la esquina superior izquierda (mismo patrón que la ventana de items): **arrastrar** mueve el radar, **doble clic** alterna `ESPRadar::bRadarMinimized` (default `false`, persistido).
- **Colapsado**: barrita ~`gripSize + 8` px con solo el grip (arrastrable, doble clic expande). Sin hit-test hole.
- **Expandido**: restaura el tamaño previo (`static s_restoredSize` capturado con `FindWindowByName("2D Radar")` al colapsar; `SetNextWindowSize(..., Always)` una sola vez). El resize manual no se pisa (solo `FirstUseEver` 220×240). Hole ajustado desde `(gripSize,0)` dejando interactivos grip (arriba-izq) y resize (abajo-der). Centro del círculo sin offset de título (`contentTop = winPos.y`).
- **Fix doble clic (compartido con items)**: `IsItemHovered() && IsMouseDoubleClicked()` — no anidado en `InvisibleButton` (release ≠ press del 2º clic).

### Archivos
- `esp_radar.hpp`: flags `bRadarIsometric`, `bScreenCompass`, `bRadarMinimized` + declaración `RenderScreenCompass()`.
- `esp_radar.cpp`: `RenderRadar()` (mapeo iso + crosshair 45° + brújula del radar + grip/colapso) y `RenderScreenCompass()` (nueva).
- `menu.cpp`: llamada a `RenderScreenCompass()` tras `RenderESP()`.
- `player.hpp`: checkboxes "Radar Isometrico" y "Brujula en Pantalla".
- `config_store.hpp`: persistencia (incluye `bRadarMinimized`).

> 📌 Detalle técnico completo en el vault → [[Radar_2D_y_Brujula_Kryptopz]]

---

## 16. Always Hit (v0.3.0+)

Checkbox **"Always Hit"** en la sección Player (`player.hpp`) → `ESPRadar::bAlwaysHit` (default `false`). Todo ataque (melee + armas de fuego) que ya tenga un target en el `hitInfoList` acierta **siempre** (chance forzada al máximo). No "inventa" hits: si no hay nadie en el cono/raycast, no hay target.

### Cómo funciona (bypass de `alwaysHitTarget` debug-only sin `Core.debug`)
- En `CombatManager.attackCollisionCheck()` (CombatManager.java:2425-2432), para cada `hitInfo` se calcula `hitInfo.chance` y luego:
  ```java
  if (DebugOptions.instance.character.debug.alwaysHitTarget.getValue())
      hitInfo.chance = MAXIMUM_TO_HIT_CHANCE;
  ```
- `alwaysHitTarget` es un `BooleanDebugOption` **debugOnly** → `getValue()` retorna `getDefaultValue()` si `!Core.debug` (BooleanDebugOption.java:29-31). **No hay setter público**, así que se escribe el campo protegido `defaultValue` (heredado de `BooleanConfigOption`) con `SetBooleanField`.
- **Clave**: NO se toca `Core.debug` → no se setea el bit `2048 (isDebugMode)` de `NetworkPlayerVariables` → el servidor no detecta modo debug (a diferencia del plan original que rompía `AntiCheatPower`).

### Implementación
- `ApplyAlwaysHit(JNIEnv*)` en `esp_radar.cpp`, llamada **cada frame** desde `hkWglSwapBuffers` (hook_opengl.cpp, hilo principal Java de render), mismo patrón que `ApplyVision360` (cache de global refs + early-exit si apagado y nunca activo).
- Cadena JNI resuelta una vez (global refs): `DebugOptions.instance → character → debug → alwaysHitTarget` → `SetBooleanField(defaultValue)`.
- ON → `defaultValue = true`; OFF → `defaultValue = false`.
- **Readback**: tras escribir, llama `getValue()` del objeto `alwaysHitTarget` y guarda el resultado en `g_JNIDebug.alwaysHitActive` (HUD de debug con `Ctrl+Shift+F9`).
- Se persiste en el `.cfg` (`bAlwaysHit`).

### Verificación en HUD de debug (Ctrl+Shift+F9)
- Toggle "Always Hit" ON → línea `Always Hit: OK (getValue = true)` en verde (confirma que `CombatManager` lee el flag activo).
- ON pero readback falla → `FAIL (getValue = false)` en rojo (la cadena JNI no resolvió o el campo no aplica).
- OFF → `Always Hit: OFF`.
- Además, el retículo de puntería muestra `hitInfo.chance = MAXIMUM_TO_HIT_CHANCE` (CombatManager.java:2430/3566) → apunta a un zombie con el toggle ON y el % debe quedar en el máximo constante.

### Seguridad en multijugador
- El cliente decide todo; el servidor valida solo distancia 2D ≤ rango+5, munición, cadencia y daño ≤ 100 (no valida línea de fuego ni ángulo).
- `PlayerHitZombiePacket` solo serializa `WeaponHit{damage, range, hitForce, hitDirX/Y, hitHead, hitLegs}` + `Fall` → el servidor nunca ve `chance`.
- `AttackCollisionCheckPacket.hitCount` = `hitInfoList.size()` → no cambia; `AttackRateChecker` (cadencia) usa `hitCount` → inalterado.
- Riesgo residual: un admin humano puede notar que nunca se falla (no hay detección automática).

### Archivos
- `esp_radar.hpp`: flag `bAlwaysHit` + declaración `ApplyAlwaysHit(JNIEnv*)`.
- `esp_radar.cpp`: implementación `ApplyAlwaysHit()` (cache global refs).
- `hook_opengl.cpp`: llamada por frame junto a `ApplyVision360`.
- `player.hpp`: checkbox "Always Hit".
- `config_store.hpp`: persistencia.

> 📌 Detalle técnico completo (incluye flujo de disparo hit-scan) en el vault → [[Sistema_Disparo_y_Balistica_PZ]]

---
## Nota: PoC "Ghost Vehicle" (fallido y revertido)

Se intentó un cheat de vehículo fantasma (atravesar paredes) vía `Bullet.setVehicleStatic`/`teleportVehicle` desde el hilo ESPRadar (tecla Ctrl+Shift+F6). **No funcionó** y se revirtió (sin rastro en código, DLL ni memoria). Causas raíz y caminos correctos documentados en el vault → [[Ghost_Vehicle_Fisica_Vehiculos_PZ]].

---

## 17. Sistema de Licencias y Activación en el Injector (v0.3.0+)

Licencia **offline** HWID+RSA-2048 con expiración (7/15/30 días). El flujo de compra-venta se simplificó: la **activación ocurre en el Injector**, no en el juego.

### Estrategia (hard gate, no soft gate)
- Se descartó el **soft-gate** (licencia validada solo en menú): los toggles son `inline bool` globales en memoria y un atacante con `WriteProcessMemory` podría reactivarlos o parchear el `if (!g_LicenseValid)`.
- La DLL **mantiene el hard gate intacto** en `OnProcessAttach` (`dllmain.cpp`): si la licencia es inválida → `MessageBox` + `FreeLibraryAndExitThread` (nunca se inicializan hooks ni quedan toggles accesibles).
- La DLL **revalida** en attach como segunda línea de defensa (el Injector no es imprescindible: el comprador podría inyectar la DLL por otra vía).

### Flujo en `Injector.exe` (requiere admin, manifest `RequireAdministrator`)
1. Calcula y muestra el **HWID** (también lo escribe en `%APPDATA%\Kryptopz\hwid.txt`).
2. Si `License::Validate()` ≠ `VALID` → menú interactivo:
   - `[1]` Copiar HWID al portapapeles (`CopyToClipboard`, CF_UNICODETEXT, UTF-8→UTF-16).
   - `[2]` Pegar licencia desde el portapapeles (`GetClipboardText`).
   - `[3]` Cargar `license.lic` (drag&drop, ruta escrita, o Enter → auto-scan en `APPDATA\Kryptopz`, carpeta del exe, Downloads, Desktop).
   - `[4]` Salir.
3. `WriteLicenseFile()` valida las 2 líneas (payload+firma) con `ValidateText()` y guarda en `%APPDATA%\Kryptopz\license.lic`.
4. Solo tras activar (o si ya había licencia válida) entra al loop de búsqueda/inyección de `ProjectZomboid64.exe`.

### Compartición de código (Client e Injector)
- El Injector compila los **mismos** fuentes del license (`../Client/src/sdk/license/{hwid,license}.{hpp,cpp}` + `public_key.hpp`) → HWID/validación idénticos.
- Para `/EHs-c-` (sin excepciones) del Injector: `ParsePayload` usa `std::from_chars` (no `std::stoll`+`try/catch`) y se extrajo `ValidateText(payload, sigB64)` compartida por `Validate()` y `WriteLicenseFile()`.
- El anti-rollback (`LastSeenEpoch` en `HKCU\Software\Kryptopz`) lo escribe solo la DLL.

### Generación de licencias (ventas)
```powershell
.\tools\license\new-key.ps1                                  # una vez: par RSA-2048
.\tools\license\gen_license.ps1 -Hwid <HWID_64hex> -Days 30  # por venta
```
El comprador copia su HWID (opción `[1]`), el vendedor genera el `license.lic` y se lo envía (pegar con `[2]` o arrastrar en `[3]`).

> 📌 Detalle completo en el vault → [[Sistema_Licencias_Kryptopz]] y [[Proceso_Venta_Licencias_Kryptopz]]

### Capa Online (Worker Cloudflare + JWT) — Injector v1.0.3 (deploy 2026-08-18)

**Modelo online-first + offline grace**: la offline sigue siendo el **hard gate** (la DLL revalida en `OnProcessAttach`); el online es una **capa delantera del Injector** (nada de HTTP en el proceso del juego).

- **Worker**: `tools/license/worker/` (Cloudflare Workers Free, `https://kryptopz-license.kryptyko.workers.dev`). `POST /activate` verifica la firma RSA-2048/SHA-256 del `license.lic` vía **WebCrypto** (clave pública embebida `PUBLIC_KEY` en `wrangler.toml [vars]`, nunca la privada) y emite **JWT HS256** (TTL 15 d). `GET /check?token=` valida firma+exp. `JWT_SECRET` = Cloudflare Secrets (no en git).
- **network.{hpp,cpp}** en `tools/license/`: wrap **WinHttp** síncrono, **cero excepciones STL** (compatible `/EHs-c-` del Injector), timeouts 5/5/6s → sin red = GRACE. Funciones `Activate(hwid,payload,sig)` + `CheckToken(token)` + helpers `token.jwt` (`%APPDATA%\Kryptopz\token.jwt`).
- **Flujo en `Injector.cpp`**: tras validar la licencia offline, `CheckLicenseOnline(hwid)` corre en un `std::thread` detach (non-blocking). Al encontrar el proceso, `IsOnlineCleared()` espera ≤15s el veredicto:
  - **OK** (token vigente o `/activate` 200) → inyecta (cachea `token.jwt`).
  - **GRACE** (timeout/sin red en check o activate) → aviso amarillo → inyecta igual (offline = backstop real).
  - **HARD_FAIL** (worker responde y rechaza: `bad_signature`/`wrong_hwid`/`expired`) → **bloquea la inyección** y sale con código 1.
- El menú `[1..4]` de activación **no cambia**. Seller tooling (`gen_license.ps1`/`keygen_gui.bat`) sin cambios.
- **Verificación network lane** (test harness `test_net.exe` contra el worker real): `Activate` → 200 + JWT(285 chars), `CheckToken` → `ok:true`, token inválido → 401 `invalid_token`. Test manual pendiente: inyección con licencia real + confirmar `token.jwt` en disco.
- `get_pubkey.ps1` exporta la clave pública → `worker/public.pem` (PEM SPKI) + `license_test.lic` con validación offline doble.
- **Guías de licencias (2 documentos separados)**: `tools/license/GUIA_VENDEDOR.md` (operativo de ventas: generar/enviar/debug + mapa de los 10 escenarios del comprador, offline/online/GRACE/HARD_FAIL) y `tools/license/GUIA_USUARIO_FINAL.md` (para repartir al cliente: primer uso, pegar/cargar licencia, inyección, sin-internet, tabla de errores, falso positivo). El generador GUI (`keygen_gui.bat`) y CLI (`gen_license.ps1`) siguen vigentes y son independientes de la capa online.

---

## 18. Zoom Máximo Ampliado "Max Zoom" (v0.3.5)

Checkbox **"Max Zoom"** en Player → Visuals & Radar (`ESPRadar::bMaxZoom`, default `false`) + slider **"Max Zoom Limit"** (`ESPRadar::fMaxZoomLimit`, 2.5–4.0x, default 3.0). Amplía el tope de zoom del juego (2.5x por defecto) a un máximo configurable.

### Cómo funciona (override del array `MultiTextureFBO2.zoomLevels`)
- El zoom lo controla el array `zoomLevels` (float[], privado, MultiTextureFBO2.java:28). La rueda (`doZoomScroll → getNextZoom`) **solo navega los niveles de ese array** y `getMaxZoom() = zoomLevels[0]` → insertar el nuevo tope como primer elemento amplía el máximo real.
- `ApplyMaxZoom(JNIEnv*)` (esp_radar.cpp) se llama **cada frame** desde `hkWglSwapBuffers` (patrón `ApplyVision360`/`ApplyAlwaysHit`). Re-aplica porque el juego **resetea** `zoomLevels` en `setupMultiFBO()` (carga de partida) y `setScreenSize()` (cambio de resolución).
- ON → `SetObjectField(zoomLevels, {fMaxZoomLimit, 2.5, ..., 0.25})` + `SetFloatField(zoomedOutLevel, fMaxZoomLimit)`. OFF → restaura una copia del array original (guardada en `std::vector`).
- **jni.h local recortado**: `NewFloatArray`/`SetFloatArrayRegion`/`GetFloatArrayRegion`/`SetObjectField`/`GetArrayLength` no existen como wrappers → se invocan vía `env->functions->...` (patrón `CallStaticFloatMethod`).

### Efectos
- El scroll llega hasta `fMaxZoomLimit`; el auto-zoom de vehículo (`getMaxZoom()`) también lo respeta.
- **ESP compatible**: `fZoomFactor` (clamp `zoom < 5.0f`) acepta el nuevo tope; la proyección divide por `fZoomFactor`.
- **Costo GPU**: FBO interno escala con `displayZoom` → a 4.0x ≈ 1.6× el de 2.5x (mecanismo nativo).

### Fix "zoom clavado al mover el slider" (v0.3.6)
- **Síntoma**: al inyectar fresco con un max (p.ej. 3.8) la rueda sube/baja bien, pero al **mover el slider** de Max Zoom Limit el zoom quedaba clavado en ambos sentidos.
- **Causa**: `getNextZoom` navega con igualdad exacta `targetZoom == zoomLevels[i]`. Al reconstruir el array por cambio de slider, el nivel actual (el tope anterior) quedaba fuera del nuevo array → sin match en ninguna dirección.
- **Fix en `ApplyMaxZoom`** (cachea también `targetZoom` `float[4]`):
  1. Al reconstruir: si `targetZoom[0]` está entre 2.5 y el nuevo max, se inserta tras el tope (`{nuevoMax, curTarget, 2.5, ...}`) → subir va al nuevo tope, bajar a 2.5.
  2. ON cada frame: si `targetZoom[0] > fMaxZoomLimit` → clamp al nuevo max.
  3. OFF: si `targetZoom[0] > 2.5` → clamp al max original.
  Acceso vía `env->functions->GetObjectField`/`GetFloatArrayRegion`/`SetFloatArrayRegion` (índice 0).

### Archivos
- `esp_radar.hpp`: `bMaxZoom` + `fMaxZoomLimit` + declaración.
- `esp_radar.cpp`: `ApplyMaxZoom()` (cache global refs + `env->functions->` + sync `targetZoom`).
- `hook_opengl.cpp`: llamada por frame junto a `ApplyVision360`/`ApplyAlwaysHit`.
- `player.hpp`: checkbox + slider.
- `config_store.hpp`: persistencia.

> 📌 Detalle técnico completo en el vault → [[Zoom_Maximo_Ampliado_Kryptopz]]

---

## 19. Zombies Ignore (no daño, sin godmode/ghostmode) (v0.3.7+)

Checkbox **"Zombies Ignore"** en la sección Player (`player.hpp`) → `ESPRadar::bZombiesDontAttack` (default `false`). Los zombies no atacan al jugador local, sin activar godmode ni ghostmode. **Indetectable por el server** (sin sync de red).

### Cómo funciona
- `ApplyZombiesDontAttack(JNIEnv*)` en `esp_radar.cpp`, llamada cada frame desde `hkWglSwapBuffers` (patrón ApplyVision360/MaxZoom).
- Escribe `SystemDisabler.zombiesDontAttack` (`static boolean`, `zombie/SystemDisabler`) vía `SetStaticBooleanField` con cache de global refs.
- `IsoZombie.getShouldAttack()` (IsoZombie.java:1082) chequea `SystemDisabler.zombiesDontAttack` → si `true`, **todos** los zombies del client dejan de atacar.

### Seguridad
- Es un static del proceso cliente; **nunca** viaja por red. Cero posibilidad de detección automática.
- NO activa godmode (`GOD_MODE`) ni ghostmode (`isGhostMode()`/`INVISIBLE`). El jugador sigue visible y sólido.

### Archivos
- `esp_radar.hpp`: `bZombiesDontAttack`, `bZombiesDontAttackSystem` + `ApplyZombiesDontAttack`.
- `esp_radar.cpp`: `SetCheatDirect` en `Update()` + `ApplyZombiesDontAttack()` (cache global refs + `SetStaticBooleanField`).
- `hook_opengl.cpp`: llamada por frame junto a Vision360/AlwaysHit/MaxZoom.
- `player.hpp`: reemplazo del checkbox deshabilitado por los dos con mutua exclusión.
- `config_store.hpp`: persistencia + garantía de exclusión.

> 📌 Detalle técnico completo en el vault → [[Zombies_Dont_Attack_Kryptopz]]

---

## 20. No Bad Moodles (v0.3.9, opción C)

Sección **"No Bad Moodles"** en la pestaña Player (`player.hpp`) con **12 checkboxes individuales** → `ESPRadar::bNoBadMoodlesXxx` (default `false`). Sin godmode y **indetectable en MP**.

### Cómo funciona
- `ApplyNoBadMoodles(JNIEnv*, jclass, jobject)` en `esp_radar.cpp`, llamada desde `ESPRadar::Update()` (50ms) reutilizando `env`/`isoPlayerClass`/`localPlayerObj` ya resueltos. Early-exit si ningún toggle activo.
- Los moodles malos se derivan 100% de `CharacterStat` en `Moodle.Update()`. El cheat fuerza el stat a su mínimo (0) con `player.getStats().set(CharacterStat.X, 0.0f)` (`Stats.set` es público, Stats.java:78).
- **"No Stress" fuerza `STRESS` + `NICOTINE_WITHDRAWAL`** porque el moodle STRESS lee `getNicotineStress()` (= suma de ambos).

### Toggles
| UI | Stat | | UI | Stat |
|---|---|---|---|---|
| No Panic | PANIC (0-100) | | No Tired | FATIGUE (0-1) |
| No Stress | STRESS+NICO (0-1) | | No Hungry | HUNGER (0-1) |
| No Boredom | BOREDOM (0-100) | | No Thirsty | THIRST (0-1) |
| No Unhappi. | UNHAPPINESS (0-100) | | No Pain | PAIN (0-100) |
| No Drunk | INTOXICATION (0-100) | | No Wet | WETNESS (0-100) |
| No Discomfort | DISCOMFORT (0-100) | | No Sick | SICKNESS (0-1) |

### Seguridad en multijugador
- Los stats los calcula/persiste el **cliente**. El server solo sincroniza `BodyDamage.ZOMBIE_INFECTION`. `SyncPlayerStatsPacket` es server→client, admin-only, por eventos (comer/pet) — nunca lo envía el client. **Cero anticheat de stats**.
- Moodles NO cubiertos (dependen de BodyDamage/temperatura/peso/cadáveres/edificio): HYPERTHERMIA/HYPOTHERMIA, INJURED, HAS_A_COLD, BLEEDING, NOXIOUS_SMELL, HEAVY_LOAD, CANT_SPRINT.

### Archivos
- `esp_radar.hpp`: 12 flags + declaración `ApplyNoBadMoodles(JNIEnv*, jclass, jobject)`.
- `esp_radar.cpp`: implementación (cache statics + `set(0)`) + llamada en `Update()`.
- `player.hpp`: sección "No Bad Moodles".
- `config_store.hpp`: persistencia `bNoBadMoodles<Stat>` (12 claves).
- `version.hpp`: v0.3.9.

> 📌 Detalle técnico completo en el vault → [[No_Bad_Moodles_Kryptopz]]

---

## 21. Motor Siempre Encendido (v0.3.10)

Checkbox **"Motor Siempre On"** en la pestaña **Player** (`player.hpp`) → `ESPRadar::bVehicleAlwaysRun` (default `false`). Conduce vehículos con motor roto (condición 0) o sin combustible/batería/llave.

### Cómo funciona
- `ApplyVehicleAlwaysRun(JNIEnv*)` en `esp_radar.cpp`, llamada cada frame desde `hkWglSwapBuffers` (patrón Vision360/MaxZoom). Cache de refs globales + early-exit.
- `IsoPlayer.getInstance().getVehicle()` → `getPartById("Engine")→setCondition(100)` (elimina auto-stall en SP) → si `!isEngineRunning()` → `engineDoRunning()`.
- `engineDoRunning()` (BaseVehicle.java:7710) salta **todos** los gates de `tryStartEngine` (condición, combustible, batería, llave). El gate de conducción `CarController.update()` (CarController.java:354, exige `Running`) pasa y la aceleración fluye a Bullet.

### Seguridad en MP (clave)
- **Server autoritativo para el estado del motor** (flag 4 `VehicleUpdatePacket`, solo server→client) → el client no puede reclamar "motor Running" al server.
- **PERO la física se simula en el client** (`Bullet.controlVehicle` local) y el server la acepta con **solo** `hasAuthorization` (`VehiclePhysicsPacket.processServer`, sin validar motor/combustible). Cero anticheat de motor/fuel en `zombie\network`; solo `AntiCheatSpeed` (70 km/h).
- `VehicleEngine.update()` no corre en el client MP (`!GameClient.client`) → sin auto-apagado.
- Riesgo residual no automatizado: admin humano puede ver el coche moverse "en silencio" (motor Idle para los demás).

### Limitación
Requiere **motor instalado** (condición 0 ok). Motor removido → `getEngineState()` devuelve `Idle` forzado (BaseVehicle.java:1478) → no acelera.

### Archivos
- `esp_radar.hpp`: `bVehicleAlwaysRun` + declaración.
- `esp_radar.cpp`: implementación `ApplyVehicleAlwaysRun()`.
- `hook_opengl.cpp`: llamada por frame.
- `player.hpp`: checkbox.
- `config_store.hpp`: persistencia.
- `version.hpp`: v0.3.10.

> 📌 Detalle técnico completo en el vault → [[Motor_Siempre_Encendido_Kryptopz]]

---

## 22. Glow de Jugadores (v0.3.11)

Checkbox **"Glow Jugadores"** en la sección **Visuals & Radar** → `ESPRadar::bPlayerGlow` (default `false`) + slider **"Glow Alpha"** (`ESPRadar::fPlayerGlowAlpha`, 0.05–1.0, default `0.55`). Hace resaltar con un outline azulado a los demás jugadores a distancia (visible a través de paredes, el juego dibuja el outline en `renderlast`).

### Cómo funciona (hook en el hilo Java de render)
- `ApplyRemotePlayerGlow(JNIEnv*)` en `esp_radar.cpp`, llamada **cada frame** desde `hkWglSwapBuffers` (patrón `ApplyVision360`/`ApplyMaxZoom`, hilo principal Java de LWJGL).
- Itera `GameClient.IDToPlayerMap.values().toArray()` (mismo path de extracción que el radar) — evita `getInstance()` (que devuelve el jugador local).
- Para cada remoto llama `IsoObject.setOutlineHighlight(true)` + `setOutlineHighlightCol(0.05, 0.75, 1.0, alpha)` (`(Z)V` / `(FFFF)V`). El color es azul-cian; `alpha` configurable.
- Cachea `jclass`/`jfieldID`/`jmethodID` como global refs (`s_gameClientClass`, `s_playerMapField` (**jfieldID**), `s_valuesMethod`, `s_toArrayMethod`, `s_isoObjectClass`, `s_setOutlineHighlightMethod`, `s_setOutlineHighlightColMethod`).
- **Early-exit**: si `bPlayerGlow == false` y nunca estuvo activo, no hace JNI (0 overhead). **Transición OFF**: limpia manualmente el outline de los remotos (el juego también lo limpia en su `renderlast`, pero se fuerza para no quedar "pegado" entre desconexiones).

### Seguridad
- El outline se dibuja del lado **cliente** (render); no hay sync de red de `outlineHighlight`. Cero detección automática (el flag ni viaja por paquetes).
- El jugador local está excluido (no se self-glowea).

### Archivos
- `esp_radar.hpp`: flags `bPlayerGlow`, `fPlayerGlowAlpha` + declaración `ApplyRemotePlayerGlow(JNIEnv*)`.
- `esp_radar.cpp`: implementación (cache global refs + `env->functions->`/`GetStaticObjectField` + transición ON/OFF).
- `hook_opengl.cpp`: llamada por frame junto a `ApplyVision360`/`ApplyAlwaysHit`/`ApplyMaxZoom`.
- `render.hpp`: checkbox "Glow Jugadores" + slider "Glow Alpha" (Visuals & Radar).
- `config_store.hpp`: persistencia `bPlayerGlow` / `fPlayerGlowAlpha`.
- `version.hpp`: v0.3.11.

> 📌 Detalle técnico completo en el vault → [[Glow_Jugadores_Kryptopz]]

---

## 23. Fix de Congelaciones Progresivas — Fugas JNI y GC (v0.3.12)

Con **todos los toggles activados** el juego se degradaba en ~5-10 min (congeladas cada ~20s hasta cerrarse). Causas y fixes:

### Fuga de 3 `jclass` en el escaneo de ítems
En `esp_radar.cpp` (bloque de ítems, 1×/s) se creaban `pzArrayListClass`, `isoObjectClass`, `itemContainerClass` pero el bloque de limpieza solo liberaba 5 de 8 clases. **Fix**: 3 `DeleteLocalRef` faltantes.

### Guard RAII `JNILocalFrameGuard` (blindaje global)
Nueva clase RAII en `esp_radar.cpp` que envuelve `PushLocalFrame`/`PopLocalFrame` vía `env->functions->` (el `jni.h` local no expone los wrappers). Instanciada en `Update()` (capacidad 256) y en los 7 `Apply*` (`Vision360`, `AlwaysHit`, `MaxZoom`, `ZombiesDontAttack`, `NoBadMoodles`, `VehicleAlwaysRun`, `UnlimitedAmmo`, `RemotePlayerGlow`). **Ningún local ref sobrevive a la función** (ni con early-returns). El fallback `AttachCurrentThread` sin `DetachCurrentThread` en `hook_opengl.cpp` ya no puede acumular refs.

### `ApplyMaxZoom` cachea el `jfloatArray` como global ref
`static jfloatArray s_customArr` (funcion-level). Se crea con `NewGlobalRef` solo cuando cambia el slider; cada frame se re-aplica `SetObjectField` con el cacheado. `DeleteGlobalRef` en transición OFF. Elimina la alocación `NewFloatArray` por frame.

### `SetCheatDirect` cross-thread arreglado
`pJNI` era global y estaba adjuntado en el **hilo de inyección** (que termina tras `OnProcessAttach`) → UB desde el hilo de render con God Mode/Health ON. **Fix**: `JavaCheck()`/`AttachJVM()` refrescan `pJNI` al env del hilo actual en cada llamada (`GetEnv`, fallback `AttachCurrentThread`). Eliminado `bool reloaded`.

### Verificación
- Compilado Release x64: 0 errores (DLL + Injector).
- Snapshot archivado: `Client/Build/Release/archive/KryptopzRelease_v0.3.12_20260813_162553.dll`.
- Test manual pendiente: activar toggles de a uno y confirmar que el freeze no reaparece.

> 📌 Detalle técnico completo en el vault → [[Fugas_JNI_y_GC_Kryptopz]]

---

## 24. Telemetría Anti-Fuga en HUD de Debug (v0.3.13)

Para validar el fix v0.3.12 **en vivo**, el HUD de debug (`Ctrl+Shift+F9` → checkbox JNI Debug) ahora muestra la sección **[Mem/Refs]**:

- **Proc Private (MB) + peak**: `GetProcessMemoryInfo` con `PROCESS_MEMORY_COUNTERS_EX.PrivateUsage`. Es la memoria nativa del proceso, donde vive la **tabla de local refs** del hilo del hook → crecimiento lineal continuo = fuga residual de refs.
- **JVM Heap used/total (MB)**: `Runtime.getRuntime().totalMemory()/freeMemory()` vía JNI con global refs cacheados (`java/lang/Runtime`). Crecimiento sostenido sin cambiar toggles = fuga de heap.

`SampleMemoryTelemetry(JNIEnv*)` se llama desde `Update()` (50ms). Regla de lectura: si Proc Private crece **sin bajar** o el heap sube sostenido con un solo toggle activo → ese toggle fuga (reproducir y documentar). Si oscila/mesetea → fix OK.

### Archivos
- `esp_radar.hpp` — `JNIDebugStatus` + campos `procPrivateBytes`, `procPrivateBytesPeak`, `jvmHeapUsed`, `jvmHeapTotal`.
- `esp_radar.cpp` — `SampleMemoryTelemetry()` (forward-decl de `FindClassSafe`, `env->functions->CallLongMethod`) + llamada en `Update()` + sección `[Mem/Refs]` en el HUD.
- `version.hpp` — v0.3.13.

> 📌 Bitácora completa y protocolo de pruebas por toggle → [[Pruebas_Freezes_JNI_Kryptopz]]

---

## 25. Cierre de Fuga de Heap JVM + Aumento de Memoria (v0.3.13+)

### Contexto
Tras el fix v0.3.12, en estado **reposo (todos los toggles OFF)** el `jvmHeapUsed` subía de forma continua hasta **3070/3070** (usado == total == 0 libres) y el juego se cerraba. El tope por defecto del juego era **`-Xmx3072m`**.

### Diagnóstico: era churn de basura, no retención
Al subir el tope a **10 GB**, el `jvmHeapUsed` sube hasta ~5 GB y luego el GC **resetea a ~2 GB**. Conclusión: los objetos **sí se recolectan** (GC reciclando basura normal del juego/WorldMap), no hay retención progresiva. Con 3072m la JVM no tenía margen para correr el GC sin OOM → se veía como fuga. **Fuga dada por cerrada.**

### Regla de lectura (piso vs pico)
- **Pico** (uso máximo antes de un GC) → irrelevante, es carga normal.
- **Piso** (mínimo del heap usado tras cada GC) → si se mantiene estable (2.0 → 2.1 → 2.0…) = sin retención. Si sube en escalera continua = retención residual real.

### Mecanismo para aumentar el heap (no es via Steam)
- No se puede subir desde **Set Launch Options** de Steam (esos args van al `.bat`/launcher, no a `javaw`).
- El tope se define en **`ProjectZomboid64.json`** (junto al exe del juego): `F:\SteamLibrary\steamapps\common\ProjectZomboid\ProjectZomboid64.json` → `vmArgs` → `-Xmx…`.
- ⚠️ **Steam validate/update resetea el `.json`** → hay que reeditarlo tras verificar archivos o actualización.
- El juego debe estar **cerrado** para editar el archivo (se lee al arrancar).

### Configuración actual (`ProjectZomboid64.json`)
```json
{
	"mainClass": "zombie/gameStates/MainScreenState",
	"classpath": [".", "projectzomboid.jar"],
	"vmArgs": [
		"-Djava.awt.headless=true",
		"--enable-native-access=ALL-UNNAMED",
		"--add-exports=java.base/jdk.internal.misc=ALL-UNNAMED",
		"-Xms10g",
		"-Xmx10g",
		"-XX:+UseZGC",
		"-XX:+AlwaysPreTouch",
		"-XX:ZUncommitDelay=300",
		"-Dzomboid.steam=1",
		"-Dzomboid.znetlog=1",
		"-Djava.library.path=win64/;.",
		"-XX:-CreateCoredumpOnCrash",
		"-XX:-OmitStackTraceInFastThrow"
	],
	"windows": {
		"6.1": { "vmArgs": ["-XX:+UseG1GC"] },
		"10.0.17134": { "vmArgs": ["-XX:+UseZGC"] }
	}
}
```
- `-Xms10g -Xmx10g`: heap inicial y máximo a 10 GB.
- `-XX:+AlwaysPreTouch`: toca toda la memoria al arrancar (preasignación, evita page-faults tardíos; usa la RAM de inmediato).
- `-XX:ZUncommitDelay=300`: con ZGC, la JVM puede devolver al SO la memoria no usada tras 5 min (300s) de no usarse → evita subir el "piso" nativo del proceso.
- **Nota**: el `-Xms10g` hace que el proceso reserve 10 GB al arrancar (el HUD `jvmHeapTotal` mostrrá ~10 GB desde el inicio). Con `AlwaysPreTouch` esos 10 GB se comprometen físicamente de inmediato.
- Verificación: en el HUD debug (`Ctrl+Shift+F9` → JNI Debug), `[Mem/Refs]` muestra `jvmHeapTotal` ≈ 10240 MB y `jvmHeapUsed` oscilando (p.ej. 5→2 GB).

> 📌 Detalle técnico completo en el vault → [[Fugas_JNI_y_GC_Kryptopz]] y [[Pruebas_Freezes_JNI_Kryptopz]]

---

## 26. Always Day (v0.3.16)

Checkbox **"Always Day"** en la pestaña **Player** (`player.hpp`), junto a "Night Vision" → `ESPRadar::bAlwaysDay` (default `false`, persistido). La iluminación del render es **siempre de día** (sin tocar el reloj del juego).

### Fix v0.3.16 (el cheat nativo no aplicaba en SP)
- **Causa raíz**: `getDayLightStrength()`/`getNightStrength()` (ClimateManager.java:464/468) → `isAlwaysDayCheat()` → `PlayerCheats.isSet(ALWAYS_DAY)` = `isCheatAllowed() && cheats.contains(...)` (PlayerCheats.java:22-32). En **Solo** los 3 flags de `isCheatAllowed()` (`Core.debug || GameClient.client || GameServer.server`) son false → `SetCheatDirect("ALWAYS_DAY", true)` (v0.3.15) escribía el EnumSet pero `isSet()` devolvía false → el cheat **no tenía efecto** en SP.
- **Nuevo mecanismo**: `ApplyAlwaysDay(JNIEnv*)` (esp_radar.cpp) se llama **cada frame** desde `hkWglSwapBuffers` (patrón ApplyVision360). Escribe el override de los `ClimateFloat` directamente:
  - `dayLightStrength.setOverride(1.0f, 1.0f)` → `getDayLightStrength()` = 1.0
  - `nightStrength.setOverride(0.0f, 1.0f)` → `getNightStrength()` = 0.0
  - `ambient.setOverride(1.0f, 1.0f)` → `getAmbient()` = 1.0
  - `ClimateFloat.setOverride` (ClimateManager.java:2850, público) con `interpolate=1.0` → `calculate()` (2917-2922) fija `finalValue = override`, ignorando `internalValue`.
  - OFF (transición) → 3× `setEnableOverride(false)` restaura el clima real.
  - Re-aplicación por frame necesaria: `WeatherPeriod.update()` (866→1139) re-setea el override de `dayLightStrength` cada minuto-clima en SP.
- **Ventajas sobre el intento v0.3.15**: sin `Core.debug` (evita logging debug, asserts `MatrixStack`, bit 2048 `isDebugMode` en red y `connect-debug-used`), sin `GameClient/GameServer`, puro client-side, funciona en SP y MP, indetectable.

### Efectos
1. `SkyBox`, `LightingJNI.calculateVisionCone` (LightingJNI.java:497) y `RenderSettings` (131-132) usan los getters → render siempre con luz de día; también ilumina el cono de visión del jugador.
2. **El reloj no se toca** (sigue habiendo "noche" a nivel hora), solo la luz.
3. Zombies sin penalidad de oscuridad (`IsoZombie.java:5551` usa `getDayLightStrength()`).
4. **Indetectable**: override de floats client-side, nunca viaja por red.

> 📌 Nota del vault → [[Always_Day_Kryptopz]]

---

## 27. Full Bright (v0.3.17)

Checkbox **"Full Bright"** en la pestaña **Render** (`render.hpp`, junto a "Vision 360") → `ESPRadar::bFullBright` (default `false`, persistido). Renderiza **todas** las sprites en blanco pleno (`ColorInfo 1,1,1`): habitaciones cerradas/interiores iluminadas (se ven dentro, sin ocultación por `darkMulti`/blackout) y el exterior también (noche sin sombras).

### Cómo funciona (palanca sobre `fboRenderChunk.nolighting`)
- Se escribe `defaultValue=true` del `BooleanDebugOption nolighting` (`FBORenderDebugOptions.java:19`, debugOnly). Como `getValue()` devuelve `getDefaultValue()` si `!Core.debug` (`BooleanDebugOption.java:30`), el render lo lee como ON **sin tocar `Core.debug`** (mismo truco que Always Hit) → indetectable en MP.
- `ApplyFullBright(JNIEnv*)` en `esp_radar.cpp`, llamada **cada frame** desde `hkWglSwapBuffers` (patrón `ApplyAlwaysHit`). Cadena cacheada: `DebugOptions.instance` → `fboRenderChunk` → `nolighting` → `SetBooleanField(defaultValue)`.
- Con ON las sprites se renderizan con `ColorInfo(1,1,1)` **después** del fade de blackout (`IsoGridSquare.java:1336-1338`, `FBORenderCell.java:2307`) → gana sobre la oscuridad de cuartos no visibles.
- **Readback**: `getValue()` → `g_JNIDebug.fullBrightActive` (HUD debug `Ctrl+Shift+F9` → línea "Full Bright: OK/FAIL/OFF").
- Solo afecta el **render**; `getLightLevel()` de gameplay (visión zombie, sneaking) no cambia.

### Archivos
- `esp_radar.hpp`: `bFullBright` + `ApplyFullBright` + `JNIDebugStatus.fullBrightActive`.
- `esp_radar.cpp`: implementación + línea en HUD debug.
- `hook_opengl.cpp`: llamada por frame junto a `ApplyAlwaysDay`.
- `render.hpp`: checkbox "Full Bright".
- `config_store.hpp`: persistencia `bFullBright`.
- `version.hpp`: v0.3.17.

> 📌 Detalle técnico completo en el vault → [[Full_Bright_Kryptopz]]

---

## 28. Modo Debug en MP (`Core.debug`) — Detectabilidad (análisis)

**Veredicto**: activar `Core.debug = true` en MP es **detectable y auto-bloqueante**. Hay **2 vectores**:

1. **Auto-desconexión client-side** al conectar (`ConnectToServerState.TestTCP`, ConnectToServerState.java:191): el cliente se niega a entrar si `Core.debug` y el rol no tiene `ConnectWithDebug` (solo admin la tiene; gm NO; moderator la elimina explícitamente) → `forceDisconnect("connect-debug-used")`.
2. **AntiCheat.Power server-side (el killer)**: `getBooleanVariables()` emite el bit 2048 (`isDebugMode`) cada vez que `Core.debug=true` (NetworkPlayerVariables.java:28), viaja en `PlayerPacket{Reliable,Unreliable}.booleanVariables`, y el servidor lo valida con `AntiCheatPower` → `"invalid mode"` si tu rol no tiene `ConnectWithDebug` → `antiCheatPermission` default **2 (Kick)** con `maxSuspiciousCounter=1` → **kick al primer paquete** (logueado a chat admin + userlog).

**Por qué no se evade**: el servidor calcula la máscara desde su propia copia del rol; el bit se emite incondicionalmente en cada sync; parchear `NetworkPlayerVariables.getBooleanVariables` no es viable vía JNI de campos.

**Vía válida** (la que usa el proyecto): **no** tocar `Core.debug`; emular cada opción debug-only escribiendo `BooleanDebugOption.defaultValue` (Full Bright, Always Hit) → bit 2048 nunca se serializa → indetectable.

> 📌 Detalle técnico completo en el vault → [[Debug_Mode_MP_Kryptopz]]

---

## 29. EtherMenu Lite v1.0.5 — Cheat Menu PZ Build 42 (análisis externo)

Se analizó el cheat menu **EtherMenu Lite v1.0.5** (`F:\CODE\ethermenu\ethermenu\`, fuente abierta de unknowncheats.me) para **Project Zomboid Build 42**. A diferencia de Kryptopz (DLL C++ + JNI + ImGui), EtherMenu es **100% JVM/Lua**: corre dentro del proceso Java del juego vía **Kahlua** (Lua embebido) + **ASM 9.9.1** (inyección de bytecode) + reflection. Build Gradle 8.14.2 / JDK 25, jar `EtherMenu-1.0.5-lite.jar`.

### Mecanismos clave
1. **API Java→Lua**: `EtherLuaMethods` expone ~100 funciones globales (`@LuaMethod global=true`) por Kahlua con nombres **ofuscados y rotados cada 10s** (`SafeAPI`) + tabla global virtual con stubs (`ProtectionManagerX`) → anti-scan de `_G`.
2. **Hooks de bytecode (ASM)**: métodos estáticos `interceptStatSet` / `interceptNutritionSetCalories/Weight` / `interceptSetOverallBodyHealth` / `interceptSetHealth` inyectados en `Stats.set`, `Nutrition.*` y `BodyDamage.setOverallBodyHealth` → sobrescriben los stats **antes** de que el juego los aplique (incluso updates server-autoritativos). Es el patrón "anti-reset por server" de EtherMenu (conceptualmente análogo al re-write de Kryptopz cada 50ms, pero a nivel bytecode del proceso).
3. **God mode stealth**: `IsoPlayer.setAvoidDamage(true)` (one-shot por tick, no serializado).
4. **Zombies don't attack**: `SystemDisabler.zombiesDontAttack` (mismo flag que usa Kryptopz en [[Zombies_Dont_Attack_Kryptopz]]).
5. **Bypass debug MP**: `Core.debug = ingame && bypass && (!AC12 && server || coop || !server)` → **SÍ toca `Core.debug`** (a diferencia de Kryptopz, que nunca lo hace → ver [[Debug_Mode_MP_Kryptopz]]). Detectable por el bit 2048 si AntiCheatProtectionType12 está activo.
6. **Safe teleport**: `safePlayerTeleport(x,y)` mueve en pasos de 1 tile + `sendPlayer` por paso → evade el anticheat de distancia.
7. **Filtro de paquetes**: `EventProtector.filterIncomingPackets()` elimina de `incomingNetData` los paquetes `Validate`/`PlayerConnect`/`Login`/`PlayerUpdateReliable`; simula el protocolo "EtherHammerX" (join/heartbeat/key_rotation) por `PlayerUpdateReliable`.
8. **LuaCompiler blocklist**: bloquea compilación de mods que contengan `logExploit`, `LogExtender`, `ISLogSystem`, `PARP`, `Bikinitools`, `AVCS`, `BTSE`, `AntiCheat`, `ISPerkLog`, `KickPlayer`, `banPlayer`, etc. (anti-detector de loggers).

### UI (Lua ISPanel)
Menú por tecla **Insert** con 6 tabs (Info, Character, PlayerEditor, Visuals, Map, Settings), ~38 checkboxes de cheats, editor de skills/traits/XP, creador de ítems, menú médico, menú de mecánica de vehículos, mapa `ISWorldMap` con teleport y mini-mapa flotante, admin panel (con checks de `getAccessLevel()` comentados → disponible sin ser admin) y debug menu (con check `getDebug()` comentado → abre sin debug). Traducciones EN/ES/RU. Config en `EtherMenu/config/<name>.properties`.

### Notas
- El source entregado **no compila**: faltan `lib/`, `EtherMenu.Main`, `EtherMenu.utils.*`, `annotations.*`, `states.*`, `LicenseManager`, `GameClientWrapper` (la edición Lite loguea `NoClassDefFoundError → "Running in Lite edition"`).
- Muchas features marcan **"Logged BikiniTools" / "Type 12 / Type 8"** → requieren AntiCheat 8/12 desactivado; EtherMenu es menos "stealth" que Kryptopz.

> 📌 Detalle técnico completo en el vault → [[EtherMenu_Lite_PZ_Analisis]]

---

## 30. No Recoil (v0.3.21, aprobado)

Checkbox **"No Recoil"** en la pestaña **Player** (`player.hpp`) → `ESPRadar::bNoRecoil`
(default `false`, persistido). Escribe cada frame las stats del arma en mano (`ApplyNoRecoil`,
esp_radar.cpp ~:3415, llamada desde `hkWglSwapBuffers`):

- `setRecoilDelay(1)` + `setCriticalChance(100)` + `setAimingTime(0)` + `setAlwaysKnockdown(true)`
  sobre `HandWeapon` (tras `getInstance→getPrimaryHandItem→IsInstanceOf`).
- **Restauración robusta**: cache de originales por `getFullType()` + global ref del arma en mano;
  restaura al cambiar de arma y al apagar.
- **⚠️ Bug crítico y fix**: `setRecoilDelay(0)` producía `0/0=NaN` en
  `SwipeStatePlayer.singleShootSpeed` (PZMath.max(0.5,NaN)=NaN) → congelaba la animación del
  disparo → solo 1 tiro + pose "semisentada" hasta soltar/re-apuntar. **Fix**: `setRecoilDelay(1)`
  (mínimo no-cero) → animación sana y cadencia casi instantánea igual.
- Indetectable en MP: recoil/criticalChance/knockdown nunca viajan en `WeaponHit`.

> 📌 Detalle técnico completo en el vault → [[No_Recoil_Kryptopz]]

---

## 31. Optimal Calories / Weight (v0.3.21, SP-only)

Sección **"Optimal Nutrition"** en la pestaña **Player** (`player.hpp`): toggles
`bOptimalCalories`/`bOptimalWeight` + sliders `fOptimalCalories`(1200)/`fOptimalWeight`(80),
persistidos. `ApplyOptimalNutrition` (esp_radar.cpp ~:2951) corre cada 50ms desde `Update()`
y escribe `Nutrition.setCalories`/`setWeight` si el valor está fuera del objetivo.

**Comportamiento real (⚠️ SP-only, no es visual)**:
- **Ancla, no corrige**: el peso/calorías quedan clavados al objetivo mientras esté ON.
- **En SP** el proceso local es el server → el valor interno real se congela (no es solo
  visual: lo usan Thermoregulator, moodle de peso y `applyTraitFromWeight`).
- **En MP no funciona**: el cliente no corre `updateCalories`/`setWeight`
  (Nutrition.java:62/168, gateados por `!GameClient.client`) y el server envía
  `PlayerStatsPacket` con `nutrition.load()` cada ~1s (`statsUpdateLimit=1000ms`) → pisa
  nuestros valores.

> 📌 Detalle técnico completo en el vault → [[Optimal_Nutrition_Kryptopz]]

---

## 32. Unlimited Condition + AutoRepair (v0.3.21, Fase 4)

Sección **Player** (`player.hpp`), junto a "No Recoil": checkboxes
**"Unlimited Condition"** (`ESPRadar::bUnlimitedCondition`) y **"AutoRepair Items"**
(`ESPRadar::bAutoRepairItems`), ambos default `false`, persistidos.

### Cómo funciona (`ApplyItemRepair`, esp_radar.cpp ~:3702)
- Llamada cada frame desde `hkWglSwapBuffers` (patrón ApplyNoRecoil/UnlimitedAmmo)
  con **throttling interno ~1s** (`std::chrono::steady_clock`): escanea el inventario
  local una vez por segundo (iterar `IsoPlayer.getInventory().getItems()`, `ArrayList`
  con `size`/`get` — patrón del escaneo de ítems) → sin micro-freezes.
- **Unlimited Condition**: si `getCondition() < getConditionMax()` → `setCondition(condMax)`.
- **AutoRepair**: `setHaveBeenRepaired(0)` (solo si estaba reparado), `setWet(false)`,
  `setInfected(false)`, y limpia el visual con `getVisual()` → `removeHole(0..16)`
  (`BloodBodyPartType.MAX.index()=17`, 16 partes), `removeBlood()`, `removeDirt()`.
- Cache de todos los `jclass`/`jmethodID` como global refs + `JNILocalFrameGuard`.

### Sync al server (`SyncItemFieldsToServer`, esp_radar.cpp ~:3684) — **el ítem persiste reparado al dropearlo**
- **Pregunta clave resuelta**: un ítem reparado **solo client-side NO persiste** al
  dejarlo en el suelo — el `Transaction` de drop lleva solo IDs, el server resuelve el
  ítem **de su propia copia** (`Transaction.java:164` `getItemWithID`) y serializa con
  `IsoWorldInventoryObject.save → item.saveWithSize` (incluye condición).
- **Solución**: forjar un `SyncItemFieldsPacket` al server con `setData({player, item})`
  + `sendToServer(PacketType.SyncItemFields)`. `processServer`
  (`SyncItemFieldsPacket.java:508-510`) aplica `setCondition` **sin validar** (solo
  clamp a `[0, conditionMax]`) → la copia autoritativa del server se repara, el ítem
  dropeado persiste a full y los demás jugadores lo ven reparado.
- Helper **nuevo** (cache propio de statics) compartido conceptualmente con
  `ApplyUnlimitedAmmo`; **no se refactorizó** el código aprobado de UnlimitedAmmo
  (evitar regresión). Sync solo cuando hubo cambio real de condición → mínimo tráfico.
- `setCondition(I)V` :3020 (el overload `(I,Z)V` :2971 tiene gate
  `Core.debug && DebugOptions...unlimitedCondition`, detectable en MP → no se usa).

### Seguridad
- El estado de ítems es mayormente client-side; el server no valida condición.
- `SyncItemFieldsPacket` ya lo usa UnlimitedAmmo (aprobado). Indetectable en MP.

### Archivos
- `esp_radar.hpp`: vars `bUnlimitedCondition`/`bAutoRepairItems` + declaración.
- `esp_radar.cpp`: `SyncItemFieldsToServer()` (helper) + `ApplyItemRepair()` (throttle).
- `hook_opengl.cpp`: llamada por frame junto a `ApplyNoRecoil`.
- `player.hpp`: 2 checkboxes.
- `config_store.hpp`: persistencia.
- Snapshot: `KryptopzRelease.dll_v0.3.21_20260815_133004.dll`. Test pendiente.

---

## 33. Safe Teleport Mapa (v0.3.22, Fase 5)

Checkbox **"Teleport Mapa (clic en M)"** en la pestaña **Player** (`player.hpp`, sección **Safe Teleport**) → `ESPRadar::bTeleportArm` (default `false`, persistido) + slider **"Velocidad tiles/s"** (`fTeleportSpeed`, 1–19, default 15, persistido). Teletransporte **smooth** hacia cualquier punto elegido con clic.

### Dos modos de elegir destino (v0.3.22)
1. **Mundo visible**: con el toggle ON, **Shift + clic izquierdo** corto (<6px) sobre el suelo teletransporta a esa celda. Shift evita chocar con el clic de atacar.
2. **Mapa M** (tecla M): clic izquierdo corto sobre el destino.

### Cómo funciona (`ApplyWorldMapTeleport`, esp_radar.cpp ~:2259)
- Llamada cada frame desde `hkWglSwapBuffers` (patrón `ApplyWorldMapAllPlayers`/`ApplyRadioPositions`); early-exit si `!bTeleportArm && !bTeleportPending` (0 JNI en reposo).
- **Detección de clic**: itera `UIManager.getUI()` buscando un `UIWorldMap` con `visible=true`; detecta press/release del botón izquierdo (`Mouse.isButtonDown(0)`, `getXA/getYA`); release a <6px del press = clic.
- **Destino (mapa M)**: `UIWorldMap.getAPIv1().mouseToWorldX()/mouseToWorldY()` → `fTeleportTargetX/Y = floor+0.5`. Al armar destino llama `IsoPlayer.ensureNotInVehicle()` (patrón `TeleportPacket`).
- **Destino (clic en mundo)**: si no hay mapa abierto, `GameKeyboard.isKeyDown(42/54)` (LSHIFT/RSHIFT, keycodes LWJGL) + clic izq. corto → `UIManager.getTileFromMouse(mx, my, z)` (`(DDD)Lzombie/iso/Vector2;`) con **`Mouse.getX()/getY()` (CON zoom)** y `z = floor(getZ())`; lee `Vector2{x,y}` → `+0.5`.
- **⚠️ Fix v0.3.22 (bug solo-oeste)**: `getTileFromMouse` espera coords CON zoom (`Mouse.getX() = x * zoom`, Mouse.java:65-71). El juego pasa `mxw/myw = Mouse.getX()/getY()` (UIManager.java:533-536/646). La primera versión usaba `getXA/getYA` (sin zoom) → a zoom≠1 el tile quedaba desplazado y solo coincidía con terreno transitable hacia el oeste; el resto abortaba en el terrain-check. Corregido leyendo `getX()/getY()` para la llamada; `getXA/getYA` solo para el arrastre <6px.
- **Movimiento**: por frame, paso `step = fTeleportSpeed * dt` (dt clamp 100ms); snap al destino si `dist <= step`, si no avanza normalizado con `setX/setY/setLastX/setLastY`.
- **Terrain check por paso** (criterio `AntiCheatNoClip.checkPathClamp`): `IsoWorld.instance.getCell().getGridSquare(x,y,z)` → si `null`, `isSolid()` o `isBlockedTo(vecino)` → aborta (`bTeleportPending=false`), dejando al jugador donde está.

### Seguridad / anti-det
- `IsoPlayer.update() → sendPlayer2` (IsoPlayer.java:2106) envía `PlayerUpdateReliable` por frame al cambiar de tile → el server ve movimiento rápido legítimo (velocidad ≤ 20 t/s del `AntiCheatSpeed` → no kickea).
- No toca `Core.debug` ni forja paquetes → indetectable en MP.
- Bug fix: línea 2383 (`setLastY`) tenía un `)` de menos en `ensure(...)` → C2760; corregido.

### Archivos
- `esp_radar.hpp`: vars `bTeleportArm`, `fTeleportSpeed`, `bTeleportPending`, `fTeleportTargetX/Y` + declaración.
- `esp_radar.cpp`: `ApplyWorldMapTeleport()`.
- `hook_opengl.cpp`: llamada por frame (2 ramas).
- `player.hpp`: sección "Safe Teleport".
- `config_store.hpp`: persistencia `bTeleportArm`/`fTeleportSpeed`.
- `version.hpp`: v0.3.22.
- Snapshot: `KryptopzRelease.dll_v0.3.22_20260815_144351.dll` (mapa M), `KryptopzRelease.dll_v0.3.22_20260815_153556.dll` (clic en mundo) y `KryptopzRelease.dll_v0.3.22_20260815_155851.dll` (fix zoom clic en mundo). Test pendiente: Shift+clic en cualquier dirección (no solo oeste) y confirmar movimiento suave + aborto con pared.

---

## 34. Circulo de Mira (v0.3.23, Fase 6)

Checkbox **"Circulo de Mira"** en la pestaña **Render** → **Visuals & Radar** (`render.hpp`) → `ESPRadar::bAimCircle` (default `false`, persistido) + slider **"Radio Circulo (tiles)"** (`fAimCircleRadius`, 0.5–4.0, default 2.0, persistido). Al disparar un arma de fuego **no-escopeta**, todos los zombies dentro del círculo (centrado en el retículo, proyección iso del mundo) reciben el impacto. SP: todos (tope 9). MP: tope 3.

### Cómo funciona (inyección en `ballisticsSpreadData` + override de threshold)
Cadena balística confirmada en el source (`zombie/`):
1. `calculateHitListWeapon` (CombatManager.java:2027) arma candidatos desde `IsoWorld.instance.currentCell.getObjectList()`; ranged: gate `isHittableBallisticsTarget` (:2108-2115) = `getIsoAimingPosition().distanceTo(target) < combatConfig.get(BALLISTICS_CONTROLLER_DISTANCE_THRESHOLD)` + **LOS real** (`LosUtil.lineClear`, :2121). → **no wallhack** (sin LOS no entran al hitList).
2. `processBallisticsTargets` (:2181): para no-falloff llama `getCameraTargets`+`getTargets` (NO tocan `ballisticsSpreadData`); filtro `isValidTarget(id) || isValidCachedTarget(id)` (:2235).
3. `calculateHitInfoList` (:2330): `maxHit = getMaxHitCount()` (default 1000); filtro final `isValidTarget(id)` (:2400-2401).
4. `isValidTarget` = `isTarget || isCameraTarget || isSpreadTarget` (BallisticsController.java:314-316).

**Inyección**: `ApplyAimCircle(JNIEnv*)` (esp_radar.cpp, patrón `ApplyAlwaysDay`) cada frame desde `hkWglSwapBuffers`:
- **Override del gate inicial**: `CombatManager.getInstance().getCombatConfig().set(BALLISTICS_CONTROLLER_DISTANCE_THRESHOLD, max(original, fAimCircleRadius))` (original capturado una vez, default 2.75; restaurado en OFF). Sin esto los zombies del círculo a > 2.75 tiles ni serían candidatos.
- **Centro**: `getIsoAimingPosition()` (`IsoPlayer.getInstance().getBallisticsController()`, Vector3 campos x/y/z públicos) → `g_AimCircleCenter` (PlayerPos, para render).
- **IDs**: snapshot `g_Entities` (lock); zombies vivos con `javaId != 0` y dist 3D ≤ radio; ordenados por distancia 2D; top `cap` = MP 3 (`GameClient.client` static via `env->functions->GetStaticBooleanField`) / SP 9 (`maxBallisticsSpreadLocations`).
- **Escritura**: `float[36]` stride 4 (`[i*4]=id, +1=x, +2=z, +3=y`) en `ballisticsSpreadData` **y** `cachedBallisticsSpreadData` (`env->functions->SetFloatArrayRegion`) + counts (`env->functions->SetIntField`). → `isSpreadTarget` sustenta `isValidTarget` y sobreviven ambos filtros.
- **Timing**: `getSpreadData` :284-296 solo se llama para `isRangeFalloff()` (escopetas) y pisa ambos arrays → el círculo **no** aplica a escopetas (ya tienen AoE); `postUpdate` :436-440 resetea counts fresh por frame → re-inyección cada frame desde el hook de render.
- **Render**: `RenderAimCircle()` (esp_radar.cpp, llamada en `menu.cpp` tras `RenderESP()`) dibuja el círculo naranja 48 segmentos proyectados con la fórmula del ESP (`RenderESP`: `wx=(x-y)*64-offX; wy=(x+y)*32-(z-screenZ)*192-offY; invZoom=1/fZoomFactor*scale`).
- **`TargetEntity.javaId`**: nuevo campo capturado con `IsoMovingObject.getID()` `()I` (:349) en los 3 bloques de scan de zombies de `Update()` (getZombieList/objectList Set/IDToZombieMap).

### Seguridad
- Solo inyecta en arrays de un BallisticsController cliente y lee `g_Entities` (datos ya escaneados) → cero paquetes, cero `Core.debug`, indetectable en MP.
- MP tope 3: `hitCount` del `AttackCollisionCheckPacket` no supera el umbral `maxProjectiles*3` de `AttackRateChecker` (AntiCheatHitWeapon.java:64-69).

### Archivos
- `esp_radar.hpp`: `TargetEntity.javaId`, `bAimCircle`, `fAimCircleRadius`, `g_AimCircleCenter` + declaraciones.
- `esp_radar.cpp`: `getID()` en scans + `ApplyAimCircle()` + `RenderAimCircle()`.
- `hook_opengl.cpp`: `ApplyAimCircle(env)` por frame (2 ramas).
- `menu.cpp`: `RenderAimCircle()` tras `RenderESP()`.
- `render.hpp`: checkbox + slider Visuals & Radar.
- `config_store.hpp`: persistencia `bAimCircle`/`fAimCircleRadius`.
- `version.hpp`: v0.3.24.
- Snapshot: `KryptopzRelease.dll_v0.3.23_20260816_000102.dll`. Test pendiente: toggle ON con pistola/riffle y confirmar que los zombies dentro del círculo caen (SP todos, MP ≤3) y que no se activa AttackRateChecker; OFF restaura el disparo normal.

### Fix v0.3.24: círculo anclado a la retícula y oculto al soltar el gatillo

**Cambio visual**: el círculo ya **no se dibuja proyectado al suelo** (antes: 48 segmentos con la fórmula iso mundo→pantalla). Ahora se dibuja como la **retícula del arma**: un círculo en ESPACIO DE PANTALLA (`draw->AddCircle`) centrado en la posición de la retícula nativa y que **desaparece al dejar de apuntar**.

- **Centro en pantalla**: `IsoCamera.getScreenLeft(0) + AimingReticle.getXA(0)` / `getScreenTop(0) + getYA(0)` (misma fórmula que IsoReticle.java:134-137). Capturado por frame en `ApplyAimCircle` → `g_AimReticleScreenX/Y`.
- **Tamaño conservado**: `radiusPx = fAimCircleRadius * 64.0f * invZoom` (mismo factor `64px/tile` que usaba la proyección al suelo → el radio se ve "igual de grande").
- **Visibilidad**: `IsoPlayer.isAiming()Z` capturado antes del `DeleteLocalRef(playerObj)` → `g_AimCircleVisible = bAimCircle && aiming`. El gate es el mismo que usa la retícula vanilla (`isAiming`, IsoReticle.java:122) → soltar el gatillo oculta el círculo al instante.
- **New statics**: `s_isAimingMethod`, `s_reticleClass` (`getXA/getYA (I)I`), `s_cameraClass` (`getScreenLeft/getScreenTop (I)I`) — wrappers vía `env->functions->CallStaticIntMethod` (jni.h:419).
- **Inyección balística** (IDs en `ballisticsSpreadData` + threshold override): **inalterada**; solo cambió el render. OFF limpia `g_AimCircleVisible`.
- Snapshot `KryptopzRelease.dll_v0.3.24_20260816_025153.dll`. Test pendiente: apuntar → círculo centrado en la retícula (tamaño igual); soltar → desaparece.

> 📌 Detalle técnico completo en el vault → [[Circulo_Mira_Kryptopz]]

---

## 35. Reorganización de UI y traducción a inglés (v0.3.25)

Cambio **estético / UI** (sin cambios funcionales). Se reorganizaron las pestañas y se tradujeron los textos del menú a inglés:

### Pestaña Player
- **Engine Always On** (era "Motor Siempre On").
- **Se movieron a la pestaña Items**: `Unlimited Condition` y `AutoRepair Items` (la lógica sigue en `ApplyItemRepair`, solo cambió la UI).
- **Secciones colapsables** (un clic contrae/expande, default abiertas): "No Bad Moodles" (12 checkboxes) y "Optimal Nutrition" — vía `ImGui::CollapsingHeader(..., ImGuiTreeNodeFlags_DefaultOpen)`.
- **Safe Teleport traducido**: "Map Teleport (click M)", "Speed (tiles/s)", ayuda "World: Shift+Left-click on the ground.\nMap M: Left-click without dragging.".
- Se conservan **Always Headshot + Always Hit** (mecánicas distintas: críticos/daño vs precisión/no-fallar) con su slider"Headshot Chance" (`fAlwaysHeadshotChance`, probabilidad de crítico).

### Pestaña Render
- "Glow Jugadores" → **Glow Players**; "Radar Isometrico" → **Isometric Radar**; "Circulo de Mira" → **Aim Circle**; "Radio Circulo (tiles)" → **Reticle Radius (tiles)**.

### Pestaña Items
- Agregados `Unlimited Condition` + `AutoRepair Items` (trayectos nuevos, persistencia intacta).
- "Item Filter por Categoria" → **Item Filter by Category**; "Categoria" → **Category**; "Agregar" → **Add**; "Limpiar" → **Clear**; "Sin filtro = mostrar todo" → **No filter = show all**; "Activa al menos una categoria" → **Enable at least one category**.
- **v0.3.26**: la sección **"Item ESP Settings" ahora es colapsable** (`CollapsingHeader`, default abierto) y **los 8 checkboxes de categoría se muestran siempre** (se eliminó el gate `if (bEnableItems)`): la ventana flotante "Nearby Items (Floating)" y el filtro whitelist dependen de `bFilterXxx` aunque el ESP de cajas de suelo esté apagado. Snapshot `KryptopzRelease.dll_v0.3.26_20260816_113142.dll`.

### Archivos
- `player.hpp`: traducciones + CollapsingHeader (No Bad Moodles/Optimal Nutrition) + quitar 2 cheats.
- `render.hpp`: 4 traducciones.
- `items.hpp`: 2 cheats nuevos + traducción completa del filtro + sección colapsable v0.3.26 con categorías siempre visibles.
- `version.hpp`: v0.3.26.
- Snapshot: `KryptopzRelease.dll_v0.3.26_20260816_113142.dll`.

---

## 36. No-Jam integrado en Unlimited Ammo (v0.3.28)

El toggle **"Unlimited Ammo"** (Player) ahora también incluye el **no-jam integrado**: el arma jammed **siempre dispara** y **nunca se atasca** (`ESPRadar::bUnlimitedAmmo`, sin toggle nuevo).

### Cómo funciona (Opción A, 2 writes por frame)
`ApplyUnlimitedAmmo` (esp_radar.cpp) ya resolvía cada frame `player → getPrimaryHandItem → weaponObj` dentro del `if (isRanged)`. Se añadió en ese mismo bloque:
1. **`setJamGunChance(0)`** `(F)V` → corto-circuita `HandWeapon.checkJam()` (`chance == 0.0F → return false`, HandWeapon.java:2429) **antes del roll** → el arma jamás vuelve a atascarse (no se reproduce el rack/click de atasco).
2. **`setJammed(false)`** `(Z)V` → desatasca un jam que ya existía antes de activar el cheat (arma quedada atascada vuelve a disparar).
- `checkJam`/`checkUnJam` se invocan desde Lua (animaciones del disparo), por eso no aparecen en el source Java de combate; `isJammed` solo bloquea sonidos de loop (`IsoPlayer.java:7395/7437`) y el disparo vía animación.
- **Restauración OFF robusta** (patrón `s_originals` de NoRecoil): cachea el `jamGunChance` original por `getFullType()` la 1ª vez que se ve cada arma en ON; en la transición `!bUnlimitedAmmo && s_wasOn` restaura el original del último arma tocada (`s_lastWeaponGlobal` global ref) y limpia el cache. Al cambiar de arma en mano también restaura la anterior.

### Seguridad en MP
- El disparo es client-authoritative; el server valida distancia/municiones/daño pero **no** valida jam.
- `jamGunChance` **no viaja** en `SyncHandWeaponFieldsPacket` (solo serializa `isJammed`, ammo, round chambered, recoil...) → el server nunca re-escribe el override.
- Cero paquetes, cero `Core.debug` → indetectable (mismo nivel que No Recoil / Unlimited Condition).

### Archivos
- `esp_radar.cpp`: bloque no-jam dentro de `ApplyUnlimitedAmmo` (cache global refs + `s_origJamChance` + transición OFF).
- `esp_radar.hpp`: sin cambios (reutiliza `bUnlimitedAmmo`).
- `player.hpp`: comentario del checkbox actualizado.
- `hook_opengl.cpp`: sin cambios (ya llama `ApplyUnlimitedAmmo` por frame).
- `version.hpp`: v0.3.28.
- Snapshot: `KryptopzRelease.dll_v0.3.28_20260816_223251.dll`. Test pendiente: con Unlimited Ammo ON disparar hasta que el arma se atasque → no hay atasco y el disparo continúa; OFF restaura el jamGunChance original.

> 📌 Detalle técnico completo en el vault → [[No_Jam_Integrado_UnlimitedAmmo_Kryptopz]]

---

## 37. Rollback a v0.3.28 (revertidos Silencer MP v0.3.29 y No Bad Moodles per-frame v0.3.30)

**Base de trabajo actual = v0.3.28** (`KryptopzRelease.dll_v0.3.28_20260816_223251.dll`, fuente `f61a2bf`/`26d842b`). Las features de v0.3.29 y v0.3.30 se **revertidas por lag** reportado en juego (congelado/entrecortado estaba con ellas activas).

### Cómo se revirtió
- `git revert 330cee6` (No Bad Moodles v0.3.30) → devuelve `ApplyNoBadMoodles` al esquema previo: llamada desde `Update()` cada **50ms** (no por frame desde `hkWglSwapBuffers`).
- `git revert 0d1a2e7` (Silencer MP v0.3.29) → se elimina el toggle "Silencer MP" y `ApplySilencerMP` (bombear `isLimitExceeded()`).

### Causa probable del lag (hipótesis, no confirmada)
- **v0.3.29 (Silencer MP)**: cada ~700ms inflaba `PacketsCache` y el slice JNI del pump es pesado.
- **v0.3.30 (No Bad Moodles per-frame)**: trabajo JNI por **cada frame de render** (13 stats aunque con early-exit si todo OFF); al estar los toggles persistidos en `.cfg` podía quedar algún moodle activo y escribirse cada frame.
- **Bisect hecho**: v0.3.27 ✅ → v0.3.28 ✅ → v0.3.29 ❌ → v0.3.30 ❌. (No se probó v0.3.28 como único punto de corte: el salto a v0.3.27 fue directo tras v0.3.29; v0.3.28 quedó **confirmado funcional** en retest posterior.)

### Estado post-rollback
- `version.hpp` → `0.3.28`.
- Working tree == fuente `f61a2bf` (diff vacío en `Client/src`).
- DLL activa `Build\Release\KryptopzRelease.dll` == snapshot `v0.3.28_20260816_223251` (mismo hash).
- **Reimplementar en el futuro**: No-Jam quedó (v0.3.28). Para reintentar Silencer MP / No Bad Moodles per-frame: hacerlo **liviano** (detección del disparo puntual en vez de pump; y aplicar moodles solo cuando hay toggle activo y con throttle) y probar aislado antes de integrar.

---

## 38. Editor de Perks — DESCARTADO (no aplica en MP)

Se investigó y planificó un **editor de perks** (sliders 0-10 por skill + Max All/Reset) y se **descartó** porque en **MP los perks son server-authoritative**: el server re-sincroniza XP + `perkList` cada ~1s (`syncXp` → `PlayerXpPacket.parse` → `getXp().load()` que hace `perkList.clear()` y reconstruye, IsoGameCharacter.java:18315) → cualquier nivel escrito client-side se borra en ≤1s. La vía stealth (`SetIntField` sobre `PerkInfo.level`, evitando `GameClient.sendPerks`) no viaja por red → **no lo aplica** el server.

- **SP sí funcionaría 100%** (`setPerkLevelDebug(Perk, int)` crea la entrada en `perkList` y persiste en save; IsoGameCharacter.java:5452).
- API clave verificada: `PerkFactory.PerkList` (enumerable, PerkFactory.java:12), `Perk.getParent()` para filtrar hojas, `getPerkInfo(Perk)` → `PerkInfo.level` (`public int`, :17901).
- Plan completo (archivos, persistence `PerkLevels=Name=10;...`, v0.3.31) quedó documentado para un eventual **reintento SP-only**.

> 📌 Detalle técnico completo en el vault → [[Editor_Perks_Kryptopz]]

---

## 39. Guía de Compra — Windows Defender / Falso Positivo (v0.3.31+)

El Injector es marcado como virus por **heurística de comportamiento** (inyección de DLL = mismo patrón que malware), no por contenido: cada build nuevo vuelve a ser detectado. Se preparó `BUYERS_GUIDE.md` (raíz del workspace) para repartir a compradores, con:

- **Opción A (recomendada)**: exclusión de **carpeta** (no solo el .exe) en Seguridad de Windows + borrar del historial + SmartScreen "Ejecutar de todos modos". No apaga la protección.
- **Opción B**: **Sordum Defender Control** (`DControl.exe`, sordum.org, portable) para desactivar Defender completo mientras se juega; aviso de que deja la PC sin protección y que un Windows Update lo reactiva.
- **No se distribuye ni se escribe código que desactive AV programáticamente** — solo instrucciones al usuario final (práctica estándar del gremio).

> 📌 Nota del vault → [[Guia_Compra_Windows_Defender_Kryptopz]]

### Guía de funciones del cheat (CHEAT_GUIDE.md)

`CHEAT_GUIDE.md` (raíz del workspace) cataloga **todas** las funciones actuales (v0.3.31): teclas del menú (Insert, Ctrl+Shift+F9, Home, End, Shift+clic world / clic mapa M para teleport), pestaña Player (cheats de supervivencia, No Bad Moodles, Optimal Nutrition SP-only, Safe Teleport), Render (iluminación/cámara, Visuals & Radar, aim circle, debug HUD), Items (ESP + floating window + reparación + whitelist por categoría), Config y About, con **tabla de detectabilidad en MP** por función. Se mantiene sincronizándola con cada cambio de UI/función nueva.

> 📌 Cuando se añada/mueva una función, actualizar `CHEAT_GUIDE.md` (obligatorio junto a la memoria).

---

## 40. Fix de Nombres Duplicados / "player" Genérico en Radar y HUD (v0.3.31)

**Síntomas reportados**: (1) nombres duplicados en radar/HUD/mapa M; (2) los jugadores lejanos se veían **todos como "player"** hasta entrar en rango.

### Causas raíz (mira el diagnóstico)
1. **Nombre "Player" de los lejanos**: los lejanos no llegan al scan `IDToPlayerMap` (purga MP 5s); su única fuente era `ApplyRadioPositions` (`VoiceManagerData.data`, ~3s), que **no trae nombre** → fallback duro `entry.name = "Player"` en esp_radar.cpp (antiguo :2928-2929).
2. **Fantasma onlineId 0**: `ApplyRadioPositions` indexaba `oid = (short)i` **sin filtrar** `oid != 0`; la entrada 0 del ArrayList es el **host** (padding de `VoiceManagerData.get()`), que aparecía como un jugador llamado "Player" en el HUD AllConnected pero se salteaba en la inyección del mapa M (esp_radar.cpp:1949 `if (mp.onlineID == 0) continue`) → inconsistencia HUD vs mapa.
3. **Duplicados HUD**: un jugador en rango aparecía en "Nearby Players" (g_Entities) y en "Map Players (AllConnected)" (cache) a la vez.
4. **Mapa M usa nombre en blanco**: `ApplyWorldMapAllPlayers` inyectaba `"?"` cuando `mp.name` estaba vacío → nombres ilegibles.

### Fix (todo client-side, indetectable)
- **`ResolveRemotePlayerName(JNIEnv*, short)`** (nuevo helper, patrón cache global refs, `FindClassSafe`): lee `WorldMapRemotePlayers.instance.getPlayerByID(oid).getUsername()` → nombre real para facción/safehouse (los que tienen full data). Solo lectura.
- **`ApplyRadioPositions`**: `if (oid != 0 && oid != localOnlineId && ...)` (skip host fantasma); si `entry.name` está vacío se resuelve con `ResolveRemotePlayerName` (si devuelve vacío o `"???"` se deja vacío para que el render muestre `Player #<oid>`; **nunca** se escribe el genérico "Player").
- **HUD (`RenderOverlay`)**: en el cache (`bShowMapPlayersAll || bShowAllOnMap`) se `continue` en `onlineID == 0`; **dedupe** contra "Nearby Players" por nombre (`std::unordered_set`, usernames únicos) para que un jugador en rango no aparezca en ambas secciones; display `Player #<oid>` cuando no hay nombre (antes "???").
- **Radar 2D (`RenderRadar`)**: **sin cambios** — sigue dibujando solo `g_Entities` (jugadores dentro de `fESPMaxDistance`). Se probó un bloque de markers de lejanos (cache) pero el usuario lo rechazó: **el radar solo debe mostrar a los que están en rango del radar**; los lejanos se ven en el mapa M y en el HUD AllConnected.
- **Mapa M (`ApplyWorldMapAllPlayers`)**: fallback de `setFullData` pasa de `"?"` a `Player #<oid>` (el nombre real ya llega vía cache/resolución).

### Archivos
- `esp_radar.cpp`: `#include <unordered_set>`, `ResolveRemotePlayerName` (helper, cache global refs), filtros `oid != 0` en `ApplyRadioPositions`/HUD, dedupe HUD, fallback `Player #<oid>` en mapa M. **El radar 2D no cambió** (solo `g_Entities`, en rango).
- `version.hpp`: v0.3.31.
- Snapshot: `KryptopzRelease.dll_v0.3.31_20260818_150340.dll`.

> 📌 Detalle técnico completo en el vault → [[Debug_Coordenadas_Jugadores_WorldMap]] y [[Radar_2D_y_Brujula_Kryptopz]]
