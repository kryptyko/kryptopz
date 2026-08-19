# Kryptopz — Guía del Vendedor / Operativo de Ventas

> Uso interno. Cómo generar licencias, enviarlas, y qué verás en cada escenario
> del comprador (**offline puro**: firma RSA + HWID + fecha). Completar siempre
> junto con `GUIA_USUARIO_FINAL.md` (que sí se reparte al cliente).

---

## 1. Generar una licencia (emisión)

Hay **dos formas** y las dos siguen vigentes. La clave privada `keys/private.xml`
es la única que firma (la genera `new-key.ps1`, una vez, SIEMPRE en la máquina del
vendedor; nunca compartirla).

### Opción A — GUI (recomendada, Windows)
```powershell
.\tools\license\keygen_gui.bat
```
- Ventana con **Pegar / Paste** (autodetecta el HWID del portapapeles si es 64 hex),
  **7 / 15 / 30 días**, botón **Generar Licencia / Generate License**.
- Luego **Copiar al Portapapeles** (para enviar por Discord) o
  **Guardar .lic...** (para enviar como archivo).

### Opción B — CLI (scriptable / sin GUI)
```powershell
.\tools\license\gen_license.ps1 -Hwid <HWID_64hex> -Days 30
.\tools\license\gen_license.ps1 -Hwid <HWID_64hex> -Days 15 -OutPath C:\ventas\cliente_A.lic
```
Imprime HWID, duración y fecha de expiración local.

> Requisito único: `keys/private.xml` existe (lo crea `new-key.ps1`).

---

## 2. Cómo obtener el HWID (para firmar)

Pídele al comprador que ejecute el Injector una vez (o abra el juego con la DLL).
La consola imprime el HWID y **lo copia solo al portapapeles**; además lo guarda en
`%APPDATA%\Kryptopz\hwid.txt`. Basta que te mande **Ctrl+V en Discord**.

- Formato: 64 caracteres hex (`^[0-9A-Fa-f]{64}$`). Si manda otra cosa, no es el HWID.

---

## 3. Formato que se envía al comprador

Una licencia son **2 líneas** (las DOS se envían juntas):

```text
KRY1|<HWID>|<epoch_expiración>
<sig_rsa_base64>
```

Envío típico (vía web/Discord):
- **Texto**: copiar del GUI como "2 líneas" → el comprador pega en el campo de la ventana de activación.
- **Archivo**: enviar el `.lic` → el comprador usa "Cargar archivo license.lic..." o lo arrastra a la ventana.

---

## 4. Mapa de escenarios posibles del comprador

> Única capa de validación: **offline** (firma RSA + HWID + expiración + anti-rollback).
> La DLL revalida la misma licencia en el juego (`OnProcessAttach`), de modo que
> aunque alguien parchee el Injector, la DLL sigue siendo el **hard gate**.

| # | Escenario del comprador | Qué muestra el Injector | Resultado |
|---|---|---|---|
| 1 | **Usuario nuevo, sin `license.lic`** | Diálogo de activación (ventana) | Espera activación |
| 2 | **Recibe y pega la licencia por texto** | `[+] Licencia instalada y valida.` (cierra el diálogo) | Inyecta |
| 3 | **Recibe el `.lic` y lo carga** (arrastra o botón "Cargar archivo") | `[+] Licencia instalada y valida.` | Inyecta |
| 4 | **Licencia vencida** | Diálogo con "La licencia esta vencida." | Re-activar con una nueva |
| 5 | **Licencia de otro HWID** (`WRONG_HWID`) | Diálogo con "El codigo es para otra maquina." | Re-emitir para la máquina correcta |
| 6 | **Archivo corrupto / firmada con otra clave** (`CORRUPT`) | Diálogo con "Codigo invalido o corrupto." | Reenviar el `.lic` correcto |
| 7 | **Reloj del sistema retrocedido** (`TAMPERED`) | Diálogo con "Reloj del sistema manipulado." | Pedirle revisar la fecha del PC |
| 8 | **Juego abierto con la DLL ya inyectada** | `[+] Already injected.` | Nada que hacer (ya está dentro) |

- Los escenarios 1–8 dependen **solo** de la capa offline (no requiere internet).
- El único caso que reabre el diálogo con licencia presente es 4–7 (licencia instalada
  pero inválida por vencimiento / HWID / corrupción / rollback).

---

## 5. Debug de una venta que falla (troubleshooting)

1. ¿Al usuario le **aparece la ventana de activación**? → la licencia no está
   instalada o no pasa offline:
   - Chequea el HWID que firmaste vs el de la máquina (consola / `hwid.txt`).
   - Chequea que pegó/cargó la licencia correcta (2 líneas exactas).
   - Chequea la fecha del sistema del comprador (no debe estar atrasada: eso da `TAMPERED`).
   - Chequea que la licencia no esté **vencida** (compara con la fecha de expiración que imprimiste).
2. ¿El usuario dice "ya está inyectado" / `Already injected` continuo? → el juego ya
   tiene la DLL; cerrar el juego y volver a abrir para reiniciarlo.
3. ¿El usuario reporta que **no abre el menú con Insert**? → la DLL no llegó o el
   juego se cerró mientras inyectabas; repetir con el juego abierto.

### Archivos que puedes pedirle para debuggeo
- `%APPDATA%\Kryptopz\hwid.txt` → HWID real de la máquina.
- `%APPDATA%\Kryptopz\license.lic` → licencia instalada (2 líneas) para verificar.

---

## 6. Checklist post-venta (verificación interna)

```text
[ ] La licencia se firmó con keys/private.xml (la única válida).
[ ] El HWID del .lic coincide con el hwid.txt del comprador (case-insensitive).
[ ] La expiración es > ahora (no vender licencias vencidas).
[ ] El comprador pegó/cargó el .lic y vio "[+] Licencia instalada y valida."
[ ] No se compartió la private.xml en ningún canal.
```

---

## 7. Notas relacionadas

- Guía del usuario final (para repartir): `tools/license/GUIA_USUARIO_FINAL.md`.
- Guía anti-falso-positivo (Defender): `BUYERS_GUIDE.md` (raíz).
- Detalle técnico completo (HWID, firma, anti-rollback):
  vault → [[Sistema_Licencias_Kryptopz]].