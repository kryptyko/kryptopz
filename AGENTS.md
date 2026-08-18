# Reglas de Documentación e Integración con Obsidian (Memoria)

## Rutas Clave
- **Vault de Obsidian (memoria)**: `F:\memoria\memoria\`
- **Workspace de código (valkur_source)**: `F:\Usuarios\Krypto\Escritorio\CODE\pzch\valkur_source`

## Sistema de Memoria (Obsidian)
- Toda la documentación técnica, análisis de código, investigaciones y resúmenes de sesión se guardan en el vault de Obsidian (`F:\memoria\memoria\`).
- Las notas se crean/actualizan como archivos markdown dentro del vault.
- Usa el nombre de la nota como el nombre del archivo (ej: `Analisis_JNI.md`).
- Siempre enlaza notas relacionadas usando Wikilinks: `[[Nombre_Nota]]`.
- Cada nota nueva debe comenzar con YAML Frontmatter:
  ```yaml
  ---
  tags: [project-zomboid, cplusplus, jni, reverse-engineering]
  date: YYYY-MM-DD
  ---
  ```
- Usa diagramas **Mermaid** (` ```mermaid `) para documentar flujos de arquitectura y secuencias.

## Memorias Individuales por Feature (OBLIGATORIO)
Cada **feature, cheat, módulo o investigación importante** debe tener su **propia nota individual** en el vault (`F:\memoria\memoria\`), no solo un párrafo dentro de `kryptopz_memoria.md`.

- `kryptopz_memoria.md` (workspace) es el **índice/resumen general**. Las notas individuales del vault contienen el **detalle técnico completo**.
- Al implementar un cambio funcional relevante:
  1. **Crear o actualizar la nota individual** del feature en el vault (nombre descriptivo, ej: `Vision_360_PZ.md`, `Radar_2D_y_Brujula_Kryptopz.md`).
  2. Si el feature **ya existe** como nota, actualizarla (no crear duplicados).
  3. Actualizar `kryptopz_memoria.md` (workspace) con un resumen breve + Wikilink a la nota del vault.
- Estructura recomendada de cada nota individual:
  ```yaml
  ---
  tags: [project-zomboid, cplusplus, jni, reverse-engineering, <dominio>]
  date: YYYY-MM-DD
  ---
  # <Título>
  > Objetivo
  ## 1. Toggle / Uso
  ## 2. Implementación (JNI, archivos, líneas clave)
  ## 3. Efectos / Detalles técnicos
  ## 4. Archivos tocados
  ## 5. Notas Relacionadas (wikilinks)
  ```
- Notas individuales ya existentes (catálogo):
  - `JNI_ClassLoader_y_Extraccion_Entidades_PZ.md` — ClassLoader + fuentes de entidades
  - `Radar_2D_y_Brujula_Kryptopz.md` — radar 2D, modo iso, brújula, regla de metros
  - `Vision_360_PZ.md` — cheat visión 360
  - `Config_Persistente_y_Modo_Desarrollador_Kryptopz.md` — `.cfg` + `g_DevMode`
  - `ESP_Barra_Vida_Kryptopz.md` — barra de vida del ESP
  - `Proyeccion_ESP_Camara_PZ.md` — fórmula mundo→pantalla
  - `Mecanica_Headshot_Zombie_PZ.md` — headshots/golpes críticos
  - `Debug_Coordenadas_Jugadores_WorldMap.md` — jugadores en mapa
  - `Inventario_y_Loot.md` — ítems/contenedores
  - `Menu_Cheats_Kryptopz.md` — menú de cheats/compilación

## Memorias del Workspace (carga automática)
- `kryptopz_memoria.md` y `valkur_memoria.md` se cargan automáticamente en cada sesión vía `opencode.json` → `instructions`.
- `kryptopz_memoria.md` es la memoria técnica **actual** del proyecto. `valkur_memoria.md` está **obsoleta** (proyecto renombrado de Valkur a Kryptopz) y solo se conserva como referencia histórica.

## External File Loading (lazy loading)
El vault de Obsidian está fuera del workspace, por lo que **no** se precarga automáticamente.

- **CRITICAL**: Cuando una tarea requiera contexto del vault, usa la herramienta Read para cargar las notas relevantes (lazy loading basado en la necesidad real).
- NO precargues todas las notas: solo las que apliquen a la tarea específica.
- Notas relevantes según el dominio:
  - JNI / ClassLoader / fuentes de entidades → `F:\memoria\memoria\JNI_ClassLoader_y_Extraccion_Entidades_PZ.md`
  - Radar 2D / brújula / regla de metros → `F:\memoria\memoria\Radar_2D_y_Brujula_Kryptopz.md`
  - Visión 360 / FOV → `F:\memoria\memoria\Vision_360_PZ.md`, `F:\memoria\memoria\Visualizacion_Personajes_y_Mapeo.md`
  - Config persistente / modo desarrollador → `F:\memoria\memoria\Config_Persistente_y_Modo_Desarrollador_Kryptopz.md`
  - Proyección ESP / barras de vida → `F:\memoria\memoria\Proyeccion_ESP_Camara_PZ.md`, `F:\memoria\memoria\ESP_Barra_Vida_Kryptopz.md`
  - Combate / headshots / golpes críticos → `F:\memoria\memoria\Mecanica_Headshot_Zombie_PZ.md`
  - Jugadores en el mapa / WorldMap → `F:\memoria\memoria\Debug_Coordenadas_Jugadores_WorldMap.md`, `F:\memoria\memoria\Comunicacion_Posicion_Jugadores_Mapa_PZ.md`
  - Menú de cheats / estado de opciones / compilación → `F:\memoria\memoria\Menu_Cheats_Kryptopz.md`
  - Red / multijugador / paquetes → `F:\memoria\memoria\Red_y_Multijugador_PZ.md`
  - Zombis / personajes / loot → `F:\memoria\memoria\Sistema_Personajes_Zombis.md`, `F:\memoria\memoria\Inventario_y_Loot.md`, `F:\memoria\memoria\Reloot_Mecanicas_Zombie_PZ.md`
- Cuando las notes se carguen, trátalas como instrucciones de contexto válidas.

## Compilación (MSBuild)
```powershell
& 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe' Client\Kryptopz.vcxproj /p:Configuration=Release /p:Platform=x64
```
- **DLL:** `Build\Release\KryptopzRelease.dll` (raíz del workspace)
- **Injector:** `Build\Release\InjectorRelease.exe` (misma carpeta que la DLL, obligatorio: el Injector carga la DLL desde su propio directorio)

## Workflow de Código (obligatorio)
Cada vez que se modifique código C++ del cliente, seguir **siempre** este ciclo:

1. **Compilar** con MSBuild Release x64 (comando de arriba). Si el juego está abierto, avisar al usuario antes de compilar (la DLL queda bloqueada por el juego).
2. **Verificar** que la compilación terminó sin errores (solo warnings aceptables).
3. **Archivar snapshot** con `Client\archive_dll.bat` para no perder el build anterior:
```powershell
   & 'Client\archive_dll.bat' 'Build\Release\' 'KryptopzRelease.dll' '0.3.0'
   ```
4. **Actualizar la memoria** (siempre, no opcional):
   - Si el cambio es **funcional relevante**, **crear o actualizar la nota individual** del feature en el vault (`F:\memoria\memoria\`, ver "Memorias Individuales por Feature").
   - Actualizar el **resumen + Wikilink** en `kryptopz_memoria.md` (workspace).
5. **Commitear en git (SIEMPRE, no preguntar)** con mensaje en inglés/estilo de los commits anteriores, incluyendo fuentes + memoria + binarios build (.obj) + snapshot. **NO** commitear archivos accidentales (p.ej. `tools/license/Nuevo documento de texto.txt`).

## Comandos Útiles
| Acción | Comando |
|---|---|
| Compilar solo la DLL | `MSBuild Client\Kryptopz.vcxproj /p:Configuration=Release /p:Platform=x64` |
| Compilar solución (DLL + Injector) | `MSBuild Kryptopz.sln /p:Configuration=Release /p:Platform=x64` |
| Archivar build actual | `& 'Client\archive_dll.bat' 'Build\Release\' 'KryptopzRelease.dll' '0.3.0'` |
| Restaurar versión anterior | `Injector.exe "Build\Release\archive\KryptopzRelease_v{version}_{timestamp}.dll"` |

> El snapshot vive en `Build\Release\archive\` con el nombre fijo `KryptopzRelease_v{version}_{timestamp}.dll`. El nombre fijo `KryptopzRelease.dll` se mantiene para el Injector.

## Reglas de Oro del Agente
1. **Seguir las convenciones del archivo que se toca** (estilo, includes, estructura de namespaces). No reformatear código ajeno.
2. **No precargar el vault de Obsidian**: usar lazy loading solo con las notas que apliquen a la tarea (ver mapeo por dominio más arriba).
3. **Respetar los defaults actuales del proyecto**: menú oculto por defecto (`bShowMenu = false`), Item ESP apagado (`bEnableItems = false`), HUD de debug solo en modo desarrollador (`Ctrl+Shift+F9`). No "resucitar" menús/features que el usuario ocultó a propósito.
4. **Toda la config se persiste** en `kryptopz_config.cfg` (ver `Client/src/sdk/config_store.hpp` y `kryptopz_memoria.md` §11-12). Los toggles nuevos deben persistirse.
5. **No añadir comentarios al código** salvo que el usuario lo pida o el bloque lo justifique (el proyecto tiene comentarios en español, mantener ese estilo si se agregan).
6. **Compilar y archivar** tras cada cambio de código (ver Workflow de Código). Nunca entregar un build sin compilar.
7. **Commitear SIEMPRE** tras cada change funcional (ver Workflow de Código paso 5), sin preguntar al usuario. Nunca terminar una tarea con cambios sin commitear.

## Al Finalizar una Sesión
1. Resume los hallazgos clave en una nota del vault (o actualiza una existente).
2. Si se modificó código, actualiza la nota correspondiente con los cambios.
3. Crea enlaces cruzados entre notas relacionadas.
