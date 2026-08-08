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

## Memorias del Workspace (carga automática)
- `kryptopz_memoria.md` y `valkur_memoria.md` se cargan automáticamente en cada sesión vía `opencode.json` → `instructions`.
- `kryptopz_memoria.md` es la memoria técnica **actual** del proyecto. `valkur_memoria.md` está **obsoleta** (proyecto renombrado de Valkur a Kryptopz) y solo se conserva como referencia histórica.

## External File Loading (lazy loading)
El vault de Obsidian está fuera del workspace, por lo que **no** se precarga automáticamente.

- **CRITICAL**: Cuando una tarea requiera contexto del vault, usa la herramienta Read para cargar las notas relevantes (lazy loading basado en la necesidad real).
- NO precargues todas las notas: solo las que apliquen a la tarea específica.
- Notas relevantes según el dominio:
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
- **DLL:** `Client\Build\Release\KryptopzRelease.dll`
- **Injector:** `Injector\Build\Release\Injector.exe`

## Al Finalizar una Sesión
1. Resume los hallazgos clave en una nota del vault (o actualiza una existente).
2. Si se modificó código, actualiza la nota correspondiente con los cambios.
3. Crea enlaces cruzados entre notas relacionadas.
