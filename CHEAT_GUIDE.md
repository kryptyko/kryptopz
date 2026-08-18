# Kryptopz — Guía de Funciones (v0.3.31)

> Guía completa de cada función del cheat. El menú se abre con **Insert** y tiene 5
> pestañas: **Player · Render · Items · Config · About**.

---

## 0. Teclas del Menú

| Tecla | Acción |
|---|---|
| **Insert** | Abrir / cerrar el menú principal |
| **Ctrl + Shift + F9** | Modo desarrollador (muestra los checkboxes de debug/HUD en Render además del HUD) |
| **Home** | Re-inicializar los hooks gráficos (usar si el overlay desaparece) |
| **End** | Descargar la DLL (desactivar el cheat) |
| **Shift + clic izquierdo** (en el suelo, con Map Teleport ON) | Teletransporte al punto del mundo apuntado |
| **Clic izquierdo** (en el mapa M, con Map Teleport ON) | Teletransporte al punto del mapa |

> El menú está **oculto por defecto** (tienes que pulsar Insert al inyectar).
> Toda la configuración se guarda en `kryptopz_config.cfg` junto a la DLL y se
> restaura entre sesiones.

---

## 1. Pestaña Player

### Cheats Supervivencia

| Función | Qué hace | Cómo se mantiene |
|---|---|---|
| **Unlimited Carry** | Capacidad de carga infinita (peso máximo 999999 + contenedores ilimitados) | Re-aplicado cada 50ms vía `ESPRadar::Update()`; resistente a que el juego lo resetee |
| **Always Headshot** | Todos tus golpes son **críticos siempre** (100%). En zombis da daño ×2 y ~47% de headshot real (33% crítico→headshot + 14% base) | Re-aplicado en `Update()` solo en los bordes del swing (sin parpadeo de animación) |
| **Always Hit** | Todo ataque que ya tiene target en el cono acierta **siempre** (chance al máximo). No inventa hits: sin nadie delante, no pega | Escrito cada frame (bypass de `alwaysHitTarget` debug sin `Core.debug`) |
| **Zombies Ignore** | Los zombis no te atacan (flag `SystemDisabler.zombiesDontAttack`). No es godmode: sigues visible y sólido | Cada frame en el hook de render |
| **Engine Always On** | Conduce vehículos con motor roto/sin combustible/batería/llave. Requiere motor instalado | Cada frame deriva en `engineDoRunning()` |
| **Unlimited Ammo** | Munición infinita en el arma en mano | Cada frame re-llena el arma |
| **No Recoil** | Sin retroceso: `recoilDelay=1`, `criticalChance=100`, `aimingTime=0`, knockdown siempre | Cada frame sobre el arma en mano; restaura los valores originales al apagar/cambiar de arma |
| **Night Vision** | Gafas de visión nocturna (`wearingNightVisionGoggles`) | One-shot |
| **Always Day** | La iluminación del render es **siempre de día** (sin tocar el reloj del juego). Funciona en SP y MP | Override de `dayLightStrength/nightStrength/ambient` cada frame |

### No Bad Moodles (sección colapsable, 12 toggles)

Fuerza cada stat malo a 0. Sin godmode e **indetectable en MP** (los stats son client-side).

| Toggle | Stats que anula |
|---|---|
| No Panic | PANIC |
| No Stress | STRESS + NICOTINE_WITHDRAWAL (la fatiga de nicotina también) |
| No Boredom | BOREDOM |
| No Unhappi. | UNHAPPINESS |
| No Drunk | INTOXICATION |
| No Discomfort | DISCOMFORT |
| No Tired | FATIGUE |
| No Hungry | HUNGER |
| No Thirsty | THIRST |
| No Pain | PAIN |
| No Wet | WETNESS |
| No Sick | SICKNESS |

> No cubren: hiper/hipotermia, heridas, sangrado, resfriado, mal olor, carga pesada, no-correr.

### Optimal Nutrition (sección colapsable)

- **Optimal Calories** + slider objetivo (0–3000 kcal): las calorías se mantienen en el objetivo.
- **Optimal Weight** + slider objetivo (35–150 kg): el peso se congela en el objetivo.
- **⚠️ SP-only**: en multijugador el server re-sincroniza stats cada ~1s y pisa los valores.

### Safe Teleport (sección colapsable)

- **Map Teleport (click M)** + slider **Speed (tiles/s)** (1–19, default 15):
  - **En el mundo**: `Shift + clic izquierdo` corto sobre el suelo (evita conflicto con el clic de atacar).
  - **En el mapa (tecla M)**: `clic izquierdo` corto sin arrastrar sobre el destino.
  - El jugador se mueve suave hasta el punto a la velocidad configurada. Si un paso cae en
    pared/tile sólido, el teletransporte se aborta (no atraviesas muros).

---

## 2. Pestaña Render

### Iluminación y cámara

| Función | Qué hace |
|---|---|
| **Vision 360** | Cono de visión a 360° (ves en círculo completo, sin wallhack: las paredes siguen ocultando) |
| **Full Bright** | Todas las sprites en blanco pleno (interiores y noche iluminadas) |
| **Max Zoom** + slider **Max Zoom Limit** (2.5–4.0x) | Amplía el tope de zoom de la rueda del ratón |

### Visuals & Radar

| Función | Qué hace |
|---|---|
| **Enable 2D Radar** | Minimapa circular de entidades (drag-con-grip "≡", doble clic lo colapsa) |
| **Zombie ESP** | Cajas alrededor de los zombis (verdetes) |
| **Player ESP** | Cajas alrededor de los jugadores |
| **Glow Players** + **Glow Alpha** (0.05–1.0) | Outline azul-cian en otros jugadores (visible a través de paredes) |
| **ESP Boxes** | Mostrar/ocultar las cajas del ESP |
| **ESP Distance** | Texto con la distancia en metros bajo cada entidad |
| **ESP Health** | Barra de vida rojo→verde bajo cada caja |
| **Max Dist** (10–150m) | Alcance del radar y del ESP |
| **Zombie Max HP** (1–10) | Escala de salud del zombie para colorear la barra (los zombies no tienen getMaxHealth) |
| **Radar Zoom** (1–8x) | Tamaño/alcance visual del radar |
| **Radar Opacity** (0.05–1.0) | Transparencia del radar |
| **Isometric Radar** | Mapea el radar con la proyección isométrica del juego (norte a 45°), con brújula N/E/S/O + regla de metros |
| **Aim Circle** + **Reticle Radius (tiles)** (0.5–4.0) | Al disparar un arma **no-escopeta**, todos los zombis dentro del círculo centrado en la retícula reciben el impacto (SP tope 9, MP tope 3). No es wallhack: requiere línea de visión. Se oculta al soltar el gatillo |

### Checkboxes de debug (solo visibles con **Ctrl + Shift + F9**)

| Función | Qué hace |
|---|---|
| **Enable HUD Overlay** | HUD de info en pantalla (coordenadas, jugadores, zombies, JNI debug) |
| **Show Local Coords** | Muestra tus coordenadas X/Y/Z |
| **Show Nearby Players** | Lista HUD de jugadores en rango |
| **Show Map Players (WorldMap)** | Lista HUD de jugadores del mapa (solo tu facción — limitación del server) |
| **Show Map Players ALL (sin faccion)** | Lista HUD de TODOS los jugadores conectados (fuente `IDToPlayerMap`, sin censura) |
| **Show All On Map (mapa M)** | El mapa vanilla del juego (tecla M) dibuja a todos los conectados sin censura de facción ni distancia |
| **Refresco Radio (~3s)** | Refresca la posición de jugadores lejanos cada ~3s vía datos de VOIP/radio (para mantener frescos los puntos del mapa M/HUD) |
| **Cache TTL (s)** (30–900) | Cuánto vive un jugador en el cache antes de purgarse (default 300/30s) |
| **Show Nearby Zombies** | Lista HUD de zombis cercanos |
| **Show JNI Debug** | Sección de telemetría (refs JNI, memoria del proceso y heap de la JVM) |

---

## 3. Pestaña Items

### Item ESP Settings (sección colapsable)

- **Enable Item ESP**: dibuja cajas sobre ítems del suelo (tirados y en contenedores).
- **Nearby Items (Floating)**: ventana flotante arrastrable que lista los ítems cercanos
  con su distancia sin necesidad de abrir el menú (anclada arriba-derecha).
  - **Grip "≡"**: arrastra la ventana; **doble clic en el grip** expande/colapsa la lista.
  - Los **8 filtros de categoría** (Melee, Firearms, Ammo, Food, Medical, Literature,
    Clothing, Other) controlan qué ítems se escanean y se muestran (afectan a las cajas
    ESP, a la ventana flotante y a request-loot).

### Reparación de ítems

- **Unlimited Condition**: todos los ítems del inventario se mantienen a condición máxima
  (re-escaneo ~1s).
- **AutoRepair Items**: limpia ítems reparados/usados (quita agujeros, sangre, suciedad,
  infección, estado "reparado"). El ítem **persiste reparado** al dejarlo en el suelo
  (se sincroniza al server de forma transparente).

### Item Filter by Category (whitelist por categoría)

- Selecciona una categoría activa en el combo y agrega patrones de texto (substring,
  no distingue mayúsculas).
- Solo se muestran ítems que coincidan con al menos un patrón de su categoría.
- **Sin patrones = mostrar todo** de esa categoría. Ej: en "Firearm" agregar `Pistol`
  filtra solo pistolas; `M9` para un modelo concreto.
- Botones: **Add** (agregar patrón), **Clear** (vaciar la categoría), **x** (quitar un patrón).

---

## 4. Pestaña Config

| Opción | Qué hace |
|---|---|
| **Scroll through Kryptopz** | ON: el scroll de la rueda pasa a ImGui (menú) en vez de al juego |
| **Click through Kryptopz** | ON: los clics pasan al juego incluso con ventanas flotantes encima |
| **Reload Java Hook** | Re-conecta el hook JNI (usar si el overlay deja de leer el juego tras un cambio de resolución/partida) |

---

## 5. Pestaña About

Muestra estado de la licencia: **Licencia**, tiempo restante y el HWID de la máquina.

---

## 6. Notas de Seguridad en Multijugador

| Función | Detectabilidad |
|---|---|
| Unlimited Carry, Always Day, Always Headshot, Always Hit, No Recoil, Unlimited Ammo/No-Jam, Zombies Ignore, No Bad Moodles, Unlimited Condition/AutoRepair, Glow, ESP/radar | **Indetectable** (solo client-side, sin paquetes, sin tocar `Core.debug`) |
| Always Hit | El server no ve `chance`; solo un admin humano podría notar que nunca fallas |
| Engine Always On | El server ve el vehículo moverse en silencio (motor idle) si un humano lo mira |
| Map Teleport | Velocidad ≤ 19 tiles/s (bajo el límite 20 t/s del AntiCheatSpeed) |
| Aim Circle | MP tope 3 impactos (bajo el umbral de `AttackRateChecker`) |
| Optimal Nutrition | **NO funciona en MP** (el server pisa los stats cada ~1s) |
| Map Teleport / WorldMap | Requiere activar solo con cuidado: el mapa M inyectado es client-side (indetectable) |

> **Regla general**: nada toca `Core.debug` → el bit 2048 de `NetworkPlayerVariables`
> (modo debug en red) nunca se serializa → el server no te detecta como modo debug.

---

## 7. Solución de Problemas

| Problema | Solución |
|---|---|
| El menú no aparece | Pulsa **Insert**. Si inyectaste con una licencia ya activa, la DLL abre el overlay directo |
| Overlay desaparece tras cambiar resolución | Pulsa **Home** (re-inicializa hooks) |
| El HUD/checkboxes debug no se ven | Activa **Ctrl + Shift + F9** (modo desarrollador) |
| Congelaciones tras varios minutos | Es normal con caches grandes: baja **Cache TTL** o apaga "Show All On Map" |
| El juego cierra con Out Of Memory | Revisa el `-Xmx` del `ProjectZomboid64.json` (10 GB configurados) |
| El radar no muestra a los lejanos | Es por diseño: el radar 2D solo muestra jugadores dentro de "Max Dist"; los lejanos se ven en el mapa M y el HUD |