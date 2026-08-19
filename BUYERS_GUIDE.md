# Kryptopz — Guía para Compradores (Windows Defender / Inyección)

> Esta guía explica por qué tu antivirus puede marcar el Kryptopz y cómo configurar
> Windows para que funcione correctamente. Léela completa antes de usarlo.

---

## 1. Por qué Defender marca el Kryptopz como "virus"

El Kryptopz es una **DLL inyectada** en el proceso del juego (`ProjectZomboid64.exe`).
Para inyectarse, el Injector abre el proceso del juego, escribe memoria remota y lanza
código ahí dentro — el mismo patrón de comportamiento que usa el malware real.

Por eso Windows Defender lo marca automáticamente, **sin importar qué tan "limpio" sea
el código**: la heurística de comportamiento no distingue una herramienta legítima de un
troyano que hace lo mismo. **Esto no es un error**: es el diseño de defensa de Windows.

Algunos AV también marcan al propio **Sordum Defender Control** (sección 3) como
`HackTool:Win32`, por la misma razón (servicio para desactivar Defender).

---

## 2. Opción A (RECOMENDADA): Exclusión de carpeta

No apaga nada, solo le dice a Defender que ignore la carpeta donde viven el Injector
y la DLL. Es la opción más simple y segura.

### Pasos en Windows 10 / 11

1. Abre **Seguridad de Windows** (icono del escudo en la barra de tareas).
2. Ve a **Protección contra virus y amenazas**.
3. Toca **Administrar la configuración** (o "Virus & threat protection settings").
4. En **Exclusiones**, toca **Agregar o quitar exclusiones** → **Agregar exclusión** →
   **Carpeta**.
5. Selecciona la **carpeta completa** donde pusiste el Kryptopz
   (por ejemplo `C:\Kryptopz\` o `C:\Users\<tu usuario>\Desktop\Kryptopz\`).
6. Si ya te lo había marcado: en Seguridad de Windows →
   **Protección contra virus y amenazas** → **Historial de protección** → borra la
   detección (opción "Restaurar") y vuelve a ejecutar el Injector.

### Consejos clave

- **Agrega la carpeta, NO solo el .exe**: cada build nuevo de la DLL cambia de hash y
  Defender volvería a marcarla individualmente. La exclusión por carpeta cubre todos los
  builds presentes y futuros.
- Si usas la carpeta del proyecto (`Build\Release\`), también vivate la subcarpeta
  `archive\` queda cubierta sola.
- Con exclusión de carpeta **siempre seguiá activa la protección del resto de tu PC**.

### Windows Defender SmartScreen (aviso azul "No reconocido")

Al arrancar el Injector por primera vez puede aparecer un aviso azul "Windows protegió tu
PC". Toca **Más información** → **Ejecutar de todos modos**. Si cerraste el aviso sin
ejecutarlo, borra la detección del historial (paso 6) y vuelve a intentar.

---

## 3. Opción B: Sordum Defender Control (apaga Defender)

Para quien prefiere **desactivar Defender por completo** mientras usa el Modo Juego /
cheats. Es una utilidad pública y gratuita (no es parte del Kryptopz).

> ⚠️ **Con Defender apagado, tu PC queda sin protección antivirus activa mientras el
> Kryptopz esté corriendo. Es tu decisión. Cuando termines de jugar, vuelve a activarlo.**

1. Descarga **Sordum Defender Control** desde el sitio oficial: `sordum.org`
   (busca "Defender Control" en Google; **evita** mirrors/links no oficiales).
2. Descomprime el ZIP y ejecuta **`DControl.exe`** como administrador
   (clic derecho → "Ejecutar como administrador").
3. Clic en el botón **Disable Windows Defender**.
4. Opcional: el mismo botón puede desactivar el **Firewall** si es necesario.
5. Ejecuta el Injector y juega con normalidad.
6. Al terminar: **Enable Windows Defender** para reactivarlo.

### Notas

- Defender puede marcar a `DControl.exe` como `HackTool` → es un falso positivo por su
  función; hay que permitirlo (opción B es para usuarios que aceptan esto).
- Algún Windows Update / "feature update" puede **re-activar Defender solo**. Si un día
  "vuelve el virus", repite el paso 3.
- En Windows 11 los pasos son iguales a nivel de botones (puede pedir confirmación de
  configuración de seguridad).

---

## 4. Verificación de licencia online (a partir de Injector v1.0.3)

Al arrancar, el Injector **comprueba online** (cloud de licencias) que tu `license.lic`
sigla siendo válida. **No necesitas hacer nada**; el flujo es automático:

- **Con internet**: se valida contra el servidor y se guarda un token temporal
  (`token.jwt`). Todo normal.
- **Sin internet (o servidor caído)**: el Injector muestra un **aviso amarillo**
  ("No connection... proceeding") y **entra igual** (modo offline). La licencia que
  ya tenías instalada sigue funcionando.
- Solo si la licencia es **rechazada** por el servidor (firma/HWID/vencimiento) se
  bloquea la inyección — eso es señal de que la licencia no es válida para este PC.

> El proceso del juego nunca se conecta a internet por esto; solo el Injector.

---

## 5. Resumen rápido

| Situación | Qué hacer |
|---|---|
| Aviso "Virus/troyano" al inyectar | Opción A: exclusión de carpeta + borrar del historial |
| Aviso azul SmartScreen "No reconocido" | Más información → Ejecutar de todos modos |
| Defender no te deja ni abrir el exe | Opción A (exclusión) o Opción B (DControl) |
| Volvió el aviso tras un update de Windows | Repetir la exclusión (A) o reactivar DControl (B) |
| No quieres apagar tu protección | Usar solo la Opción A (recomendada) |

---

## 6. Soporte

Si después de seguir esta guía el Kryptopz sigue sin inyectar o tu AV bloquea algo más:
- Comprueba que estás ejecutando el Injector como **administrador** (clic derecho →
  Ejecutar como administrador).
- Verifica que el juego está abierto antes de inyectar y que no hay otro AV activo
  (algunos vienen por defecto en el PC del fabricante).
- Reporta el mensaje exacto del antivirus para poder ayudarte.