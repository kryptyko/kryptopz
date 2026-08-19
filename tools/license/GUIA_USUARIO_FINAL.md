# Kryptopz — Guía del Usuario Final

> Cómo activar y usar Kryptopz. Requiere **Windows 10/11**, projector Zomboid en
> Steam, y ejecutar el Injector como **Administrador**. La licencia es **offline**
> (no necesita internet): una sola activación valida HWID + fecha de expiración.

---

## 1. Requisitos

- Windows 10/11 (64 bits).
- **Project Zomboid** instalado (Steam, Build 42).
- El **Injector.exe** (con la DLL junto a él, en la misma carpeta).
- Ejecutar siempre el Injector **como Administrador** (clic derecho → "Ejecutar como
  administrador").

> Si Windows Defender lo marca como virus (falso positivo por inyección de DLL),
> leer `BUYERS_GUIDE.md`. No hace falta crear excepciones de red ni nada de internet.

---

## 2. Primer uso (activar la licencia)

1. Abre **Project Zomboid** y entra a un mundo/servidor.
2. Ejecuta el **Injector** como administrador. Su consola te mostrará tu **HWID**
   (un código de 64 caracteres) y lo **copia solo al portapapeles**. Se abrirá la
   **ventana de activación** (diálogo) con tu HWID ya seleccionado.
3. Envía ese HWID al vendedor (basta con pegarle Ctrl+V, el texto que ya se copió).
4. Recibirás tu **licencia** de una de estas formas:
   - **Texto** (2 líneas) → **pégalo en el campo de la ventana** (clic en el campo
     y Ctrl+V) y pulsa **"Activar"**.
   - **Archivo** `.lic` → pulsa **"Cargar archivo license.lic..."** o **arrastra el
     archivo a la ventana**; se valida al instante.
5. Cuando la licencia sea aceptada verás `[+] Licencia instalada y valida` en la
   ventana, esta se cierra y el Injector pasa solo a inyectar la DLL en el juego.

> La licencia queda guardada en `%APPDATA%\Kryptopz\license.lic`. Solo tienes que
> activarla **una vez**.

---

## 3. Uso diario

1. Abre el juego y entra a un mundo/servidor.
2. Ejecuta el **Injector como administrador**.
3. Verás `[+] Licencia valida` y la DLL se inyectará automáticamente.
4. Dentro del juego presiona **Insert** para abrir/cerrar el menú de Kryptopz.

> ¿No abre el menú? Vuelve a cerrar y abrir el juego y repite. El Injector no puede
> inyectar si el juego está cerrado.

---

## 4. La licencia venció o se equivocó de PC

- **Vencida**: el Injector abrirá la ventana de activación; deberás pedirle al
  vendedor una licencia nueva y repetir el paso 2 (la nueva sobrescribe la anterior).
- **Otro HWID**: la licencia es por máquina. Si cambiaste de PC, pide una licencia
  para el HWID nuevo (el que muestra el Injector en esa máquina).
- **Reloj atrasado**: la licencia valida la fecha de tu sistema. Asegúrate de que tu
  PC tenga la **hora/fecha correcta** (Configuración → Hora e idioma → Fecha y hora →
  Sincronizar ahora).

---

## 5. Troubleshooting rápido

| Problema | Solución |
|---|---|
| Se abre la ventana de activación al arrancar | Licencia no instalada, vencida o de otra máquina → activar (paso 2) |
| "El codigo es para otra maquina" | La licencia es de otro HWID → pedir una para esta máquina |
| "La licencia esta vencida" | Pedir una licencia nueva al vendedor |
| `[+] Already injected.` | El juego ya tiene la DLL; cerrar y reabrir el juego |
| Menú de juego no aparece con Insert | Reabrir el juego y volver a inyectar |
| Inyecta pero al rato el juego se cierra | Revisar fecha/hora del sistema; si persiste, contactar al vendedor |
| Blockwork Windows Defender | Ver `BUYERS_GUIDE.md` (agregar excepción de carpeta) |

---

## 6. Notas

- La licencia es por HWID (máquina). Pegarla/instalarla en otra máquina no funciona.
- No compres licencias a terceros; solo al vendedor que te emitió tu HWID.
- Guía detallada de todas las funciones del menú: `CHEAT_GUIDE.md`.