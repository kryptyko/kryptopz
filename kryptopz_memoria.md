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
*Documento generado tras la resolución de errores de JNI ClassLoader y el escaneo exitoso del mapa multijugador.*
