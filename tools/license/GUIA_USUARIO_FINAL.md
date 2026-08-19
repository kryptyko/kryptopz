# Kryptopz — Guía de Instalación y Activación (Usuario Final)

> Léela completa antes de usar. Si algo "falla", busca tu caso en la sección 6.
> Si tu antivirus marca el Kryptopz, mira la sección 8.

---

## 1. Qué necesitas

- **Windows 10 / 11** y ejecutar todo como **administrador** (clic derecho →
  "Ejecutar como administrador").
- El juego **Project Zomboid** instalado y actualizado.
- Internet **opcional**: el Kryptopz funciona sin conexión (más abajo se explica).

---

## 2. Primer uso (sin licencia)

1. Ejecuta `InjectorRelease.exe` como administrador.
2. Verás una ventana con tu **HWID** (un código de 64 caracteres). El programa lo
   **copia solo al portapapeles**.
3. Manda ese HWID por Discord/Chat al vendedor con **Ctrl+V**.
   (Si no se copió solo, dentro del menú usa **`[1]`** → "Copiar HWID".)
4. El vendedor te devuelve tu **licencia** (2 líneas de texto o un archivo `.lic`).

---

## 3. Instalar tu licencia

Abre el `InjectorRelease.exe` como administrador y elige **UNA** de estas dos formas:

### Opción A — Pegar el texto (más rápido)
1. Copia con **Ctrl+C** las **2 líneas** que te envió el vendedor (no agregues nada más).
2. En el menú del Injector pulsa **`[2]`** → "Pegar licencia desde el portapapeles".
3. Debe aparecer: `[+] Licencia instalada y valida.`

### Opción B — Cargar el archivo `.lic`
1. Pulsa **`[3]`** → "Cargar archivo license.lic".
2. Puedes **arrastrar el archivo** a la ventana, escribir la ruta, o pulsar **Enter**
   para que lo **busque automáticamente** (en Descargas / Escritorio).
3. Debe aparecer: `[+] Licencia instalada y valida.`

> Consejo: también puedes dejar tu `.lic` en cualquier carpeta y darle **Enter**
> (auto-scan) en el futuro; o guardarlo como `%APPDATA%\Kryptopz\license.lic`.

---

## 4. Inyectar (usar el cheat)

1. **Abre Project Zomboid** primero (puede tardar en cargar).
2. Ejecuta `InjectorRelease.exe` como administrador.
3. Verás mensajes en inglés tipo:
   - `[+] License verified online.` → todo OK (se validó por internet).
   - `[!] No connection to license server. Proceeding...` → **no hay internet**,
     entra igual (ver sección 5).
   - `[+] Injected.` → **¡ya está dentro!**
4. En el juego pulsa **`Insert`** para abrir el menú de cheats.

---

## 5. Sin internet o sin conexión al servidor

El Kryptopz funciona **aunque no tengas internet**:
- El Injector comprueba online pero, si no hay conexión o el servidor no responde,
  muestra un **aviso amarillo** y **continúa igual** (inyecta usando tu licencia instalada).
- Tu licencia sigue siendo válida por el período que compraste. Los días corren
  según la fecha del sistema (no necesita internet para contar).

---

## 6. Qué puede salir y qué significa

| Lo que ves | Qué significa | Qué hacer |
|---|---|---|
| **El menú no sale / dice "No valid license installed"** | Falta la licencia o la instalada no sirve | Ve a la sección 3 (pegar o cargar tu `.lic`) |
| **`[+] Injected.`** | Ya quedó inyectado | Pulsa `Insert` en el juego |
| **`[+] Already injected.`** | El juego ya tenía el cheat | Cierra el juego si quieres reiniciarlo |
| **"License rejected by server"** | El servidor dice que la licencia no es válida para esta máquina | Revisa el HWID (sección 2) y vuelve a pedir tu licencia |
| **`[-] El portapapeles no contiene una licencia valida`** | Pegaste algo que no son las 2 líneas correctas | Vuelve a copiar las 2 líneas exactas y pulsa `[2]` |
| **`[-] No se pudo instalar la licencia desde esa ubicacion`** | El archivo `.lic` no sirvió o la ruta está mal | Asegúrate de arrastrar el `.lic` (no el `.zip`), pulsa `[3]` y **Enter** |
| **El juego no arranca / se queda en negro** | ¿Lo has ejecutado siempre como administrador? | Clic derecho → Ejecutar como administrador |
| **El modo juego no abre con `Insert`** | La DLL no llegó o se cerró el juego mientras inyectabas | Repite la sección 4 con el juego ya abierto |

---

## 7. Límites y calma

- El HWID es **por máquina**: la licencia que te dieron es para **esta PC**.
  Si cambias de PC, pide una licencia nueva con el HWID de la otra.
- No compartas tu archivo de licencia: si otra persona lo publica con su HWID,
  no funcionará en tu PC (no hay riesgo, pero es mala práctica).
- El token `token.jwt` que se crea en `%APPDATA%\Kryptopz\` es un "comprobante"
  temporal de la validación online; es normal que exista.

---

## 8. Tu antivirus lo marca como virus (importante)

Es un **falso positivo**: el Kryptopz se inyecta en el proceso del juego y los
antivirus ven eso como comportamiento de malware. **No es un virus real.**

→ Sigue la guía dedicada: **`BUYERS_GUIDE.md`** (exclusión de carpeta en Windows
  Defender — la opción recomendada — o apagar Defender con Sordum).

---

## 9. Soporte

Si nada de esto resuelve tu caso, reporta al vendedor **exactamente qué texto**
muestra la ventana del Injector (los mensajes `[+]`/`[-]`/`[!]`) y si estás
usando internet o no. Con eso puede diagnosticar.

---

## 10. Notas

- No necesitas técnicos: pegar texto o arrastrar el `.lic` es todo lo que se pide.
- La **verificación online es automática**; no hay que "activar por web" manualmente.
- El proceso del juego **nunca** se conecta a internet por la licencia (solo el
  Injector lo hace).