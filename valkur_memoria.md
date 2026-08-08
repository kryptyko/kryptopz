# Valkur - Project Zomboid ESP/Radar (Memoria Técnica)

> **⚠️ OBSOLETA / SUSTITUIDA**: Esta memoria es histórica. El proyecto fue renombrado de **Valkur** a **Kryptopz** y toda la documentación vigente vive en **`kryptopz_memoria.md`** (raíz del workspace). Consulta [[kryptopz_memoria]] para el estado actual.

## Resumen del Proyecto
Valkur es una DLL desarrollada en C++ diseñada para inyectarse en **Project Zomboid**. Su objetivo principal es extraer información del estado del juego en tiempo real utilizando **JNI (Java Native Interface)** y mostrar un overlay gráfico (ESP/Radar) usando **OpenGL** e **ImGui**.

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

## 4. Renombramiento a Kryptopz y Ajustes de Radar
El proyecto fue renombrado globalmente de Valkur a **Kryptopz** a petición del usuario.
El radar 2D se configuró para moverse libremente por la pantalla con el ratón, se aumentó su transparencia para no obstruir la visión del juego y se filtraron los cadáveres (`IsoDeadBody`) para que no saturen la pantalla.

---

## 5. Escaneo de Ítems y Contenedores (Optimizado)
Inicialmente, el escaneo de ítems tirados en el suelo (`IsoWorldInventoryObject`) presentaba problemas ya que no aparecían si estaban estáticos.

### Solución con `IsoGridSquare`
La forma correcta de leer el mundo sin perder objetos estáticos es iterando los `IsoGridSquare` (cuadrículas) alrededor del jugador.
1. Se obtiene la celda actual del mundo (`currentCell = IsoPlayer.getCell()`).
2. Se itera en un rango de coordenadas X e Y alrededor del jugador.
3. Se obtiene cada cuadrícula (`square = currentCell.getGridSquare(x, y, z)`).
4. Dentro del `square`, se obtienen los objetos de la cuadrícula (`square.getObjects()`).
5. Se verifica si el objeto es un ítem en el suelo o si implementa la interfaz `ItemContainer` (baúles, estanterías, mochilas en el suelo).

### Filtrado por Categorías de Ítems
Para evitar sobrecargar la pantalla con ítems irrelevantes, se implementó un sistema de categorías leyendo `InventoryItem.getCategory()` a través de JNI. Esto nos devuelve `String`s nativos como `"Weapon"`, `"Food"`, `"FirstAid"`, `"Literature"`, `"Clothing"`, etc. 
Se añadieron controles en el menú ImGui (bajo "Item ESP") para habilitar/deshabilitar selectivamente el escaneo de estas categorías.

---

## 6. Corrección de Inputs del Menú (ImGui WndProc)
Cuando el menú principal (`Insert`) estaba cerrado, la lista interactiva de "Container Items" del HUD no podía expandirse.
**Causa:** El `WndProc` del hook bloqueaba el paso de inputs hacia `ImGui_ImplWin32_WndProcHandler` si el menú principal estaba oculto.
**Solución:** Se pasó el input de Windows a ImGui incondicionalmente, y si el menú está cerrado, se usa `ImGui::GetIO().WantCaptureMouse` para determinar si el usuario hizo clic en la ventana del HUD (dejando que ImGui procese el clic e ignorándolo en el juego) o si el clic ocurrió fuera (dejando que el juego ataque/camine con normalidad).

---
*Documento actualizado tras la implementación del radar transparente, escaneo de contenedores por cuadrícula, filtro por categorías y arreglos de inputs de ImGui.*
