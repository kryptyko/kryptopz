# Reglas de Documentación para Obsidian

- Toda la documentación técnica, análisis de código y resúmenes de investigación deben guardarse en el vault de Obsidian.
- Usa la sintaxis nativa de Obsidian:
  - Enlaces internos (Wikilinks): `[[Nombre_De_La_Nota]]` o `[[Nombre_De_La_Nota|Texto Visible]]`.
  - Encabezado YAML Frontmatter al inicio de cada nota nueva:
    ```yaml
    ---
    tags: [project-zomboid, cplusplus, jni, reverse-engineering]
    date: YYYY-MM-DD
    ---
    ```
  - Usa diagramas de **Mermaid** (` ```mermaid `) para documentar flujos de arquitectura y secuencias.

## Integración con Cline (Antigravity IDE)
- El archivo `.clinerules` en el workspace enlaza Cline con el vault de Obsidian.
- El plugin `antigravity-cli-sidebar` en Obsidian abre un terminal donde se ejecuta `agy` (Cline).
- Las reglas de este archivo también están replicadas en el vault: `f:\memoria\memoria\.agents\AGENTS.md`.
- Ver nota de documentación: `[[Integracion_Cline_Obsidian]]`.
