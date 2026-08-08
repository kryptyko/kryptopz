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
Injector.exe "Client\Build\Release\archive\KryptopzRelease_v0.2.0_20260808_155533.dll"
```

### Número de versión en el menú
- `Client/src/sdk/version.hpp` define `KRYPTOPZ_VERSION_STRING`.
- El menú principal muestra la versión actual automáticamente ("Kryptopz v0.3.0").

---

## 5. Cheat "Always Headshot" (v0.3.0)

Toggle en el menú **Player** que fuerza `IsoPlayer.setCriticalHit(true)` via JNI (cada 50ms en `ESPRadar::Update`).

### Efectos
1. Todos los golpes son **críticos** (daño ×2 por defecto).
2. **1/3 de probabilidad de headshot** en zombis (`IsoZombie.Hit`: `isCriticalHit && Rand.NextBool(3)`).
3. Detalles completos en `f:\memoria\memoria\Mecanica_Headshot_Zombie_PZ.md`.

---

## 6. Coordenadas de Jugadores del Mapa (v0.3.0)

Nueva sección **"Map Players (WorldMapRemotePlayers)"** en el HUD que muestra todos los jugadores conocidos por el mapa (fuente: `WorldMapRemotePlayers.instance.getPlayers()`) con sus coordenadas X/Y, sin límite de distancia del radar.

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
- **DLL:** `Client\Build\Release\KryptopzRelease.dll`
- **Injector:** `Injector\Build\Release\Injector.exe`

---
*Documento actualizado tras incluir la guía rápida de compilación de la DLL y solución.*

