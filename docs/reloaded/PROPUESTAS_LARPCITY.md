# Propuestas para LarpCity (larp)

Borrador de lo que XSEmu Reloaded pediría a LarpCity (`larpcity/larp`) para hacer bien desde el
lanzador lo que hoy solo puede adivinar. **No se ha publicado nada**: ni issues ni PR. Este archivo es
para revisarlo antes. Si se envían, conviene hacerlo como issues o PR en el repositorio de LarpCity,
con sus formularios y su CI, y no como un fork.

Cada propuesta lleva:
- qué hace hoy el lanzador sin ayuda de larp;
- qué se pide;
- qué ganaría Reloaded;
- un texto de issue en inglés, listo para copiar.

Las cuatro primeras son las que pidió el encargo: archivo o IPC de estado, textos del F10 en
archivos externos, DRED y cierre ordenado. Las otras dos (logs estructurados con códigos de salida
estables, y ajustes del F10 en un `.ini` legible) vienen del mismo apartado del informe.

Ninguna obliga a larp a depender de Reloaded. Todo es opcional, se activa con una variable o un
argumento, y cualquier otro lanzador (o un script) puede usarlo igual.

---

## 1. Un archivo (o IPC) de estado

**Hoy.** Reloaded saca los FPS del título de la ventana de larp una vez por segundo
(`ProgressParsers::windowTitle`). Los atascos los saca de las líneas nuevas de `data\stalls.log` al
terminar la sesión (`RunnerReports`). No puede saber:
- cuánto falta para compilar los pipelines (el mando no responde hasta entonces);
- qué preset o escala de render está activo;
- cuántas «streaming refusals» hay.

El presupuesto de VRAM que aprende (`SessionLearning`) se guía solo por los atascos y el código de
salida.

**Se pide.** Con `LARP_STATUS_FILE=<ruta>`, larp reescribe cada segundo (no por fotograma) un JSON
pequeño, de forma atómica (escribir en `.tmp` y renombrar). Por ejemplo:

```json
{"version":1,"phase":"compiling","pipelines":{"done":1840,"total":5200},
 "fps":58.7,"frameMs":17.0,"vramBudgetMb":7400,"vramUsedMb":6900,
 "streamingRefusals":12,"preset":"series-s","upscaler":"dlss","frameGen":"off"}
```

`phase`: `starting`, `compiling`, `playing`, `paused` o `closing`. Un named pipe valdría igual, pero
un archivo es lo más sencillo para larp y para cualquier lanzador.

**Ganaría Reloaded.**
- Una barra con el porcentaje de compilación y el aviso «el mando responderá al terminar».
- FPS sin leer el título de la ventana.
- Un presupuesto adaptativo que mire la VRAM y las refusals de verdad, no solo los atascos.

**Issue (inglés):**

> **Title:** Optional status file for launchers (`LARP_STATUS_FILE`)
>
> Launchers that start larp can only guess its state today: FPS from the window title, stalls from
> `stalls.log` after the session. Could larp optionally write a small JSON status file, once a second
> and atomically (write to `.tmp`, then rename), when `LARP_STATUS_FILE` names a path? Fields that
> would help most: phase (`starting`/`compiling`/`playing`/`paused`/`closing`), pipelines built and
> total while compiling, FPS and frame time, VRAM budget and use, streaming refusals, and the active
> preset/upscaler/frame generation. Off unless the variable is set; nothing per frame. A launcher could
> then show shader compilation progress (and say the gamepad answers once it ends) and tune memory
> from real numbers. Happy to send a PR if the format sounds right.

---

## 2. Los textos del F10 en archivos externos

**Hoy.** Reloaded está en 13 idiomas, pero el menú F10 de larp está solo en inglés. Traducirlo pide
un fork de larp, que habría que publicar entero bajo GPL-3.0, y está bloqueado. `LARP_LANGUAGE`
cambia el idioma del juego, no el del menú.

**Se pide.** Que las cadenas del F10 se lean de un archivo por idioma, por ejemplo
`lang/<código>.json` junto al ejecutable o en `LARP_DATA_DIR`, con las cadenas en inglés como clave o
como id. Si falta un texto, se usa el inglés, como ahora. El idioma se elegiría con `LARP_UI_LANGUAGE`
o con el propio `LARP_LANGUAGE`. Los traductores (y Reloaded, que ya tiene el flujo de 13 idiomas)
contribuirían los archivos por PR, sin tocar el código.

**Ganaría Reloaded.** El F10 en el idioma del jugador sin fork, y la traducción hecha una sola vez
para todos los lanzadores.

**Issue (inglés):**

> **Title:** Load F10 menu strings from per-language files
>
> The F10 menu is English only, and translating it today means forking larp. Could its strings be
> loaded from `lang/<code>.json` (beside the executable or under `LARP_DATA_DIR`), keyed by the
> English text or a string id, falling back to English for anything missing? The language could come
> from `LARP_UI_LANGUAGE` (or `LARP_LANGUAGE`). Translations would then arrive as plain data PRs. We
> maintain a launcher in 13 languages and would contribute the files.

---

## 3. Un interruptor opcional de DRED

**Hoy.** Ante `DXGI_ERROR_DEVICE_REMOVED` (-2005270523), Reloaded solo puede proponer los remedios de la
tabla de LarpCity (`nv-profile`, `series-s`) y adjuntar los logs (`BugReport`, `zip-logs`). No sabe
qué estaba haciendo la GPU. DRED solo se puede activar en el proceso que crea el dispositivo D3D12,
así que el lanzador no puede hacerlo por su cuenta.

**Se pide.** Con `LARP_DRED=1`, larp activa DRED (auto-breadcrumbs y page fault reporting) al crear
el dispositivo. Si el dispositivo se pierde, escribe los breadcrumbs y la dirección del fallo en
`data\dred-<fecha>.txt` antes de salir, con el código de salida de siempre. Apagado por defecto: cuesta
entre un 2 y un 5 % de rendimiento, según Microsoft.

**Ganaría Reloaded.** El médico de cierres ofrecería «reproducir el fallo con DRED» para una sesión.
El informe para LarpCity llevaría el archivo DRED, con lo que los device removed se podrían
diagnosticar en lugar de adivinarse.

**Issue (inglés):**

> **Title:** Opt-in DRED on device removal (`LARP_DRED=1`)
>
> Device-removed crashes (-2005270523) are hard to report usefully: the launcher only sees the exit
> code. DRED can only be enabled by the process that creates the D3D12 device, so it has to come from
> larp. Could `LARP_DRED=1` enable DRED auto-breadcrumbs and page-fault reporting, and on device
> removal write the breadcrumbs and faulting address to `data/dred-<timestamp>.txt` before exiting
> with the usual code? Off by default (Microsoft quotes a 2–5% cost). Launchers could then offer
> "run once with DRED" after such a crash and attach the file to bug reports.

---

## 4. Un cierre ordenado (y una pausa)

**Hoy.** Para cerrar larp, Reloaded le manda `WM_SYSCOMMAND/SC_CLOSE` a su ventana (catálogo:
`"stop": "sysCommandClose"`). Si al cabo de 10 s (`stopGraceMs`) no ha salido, termina el árbol de
procesos. El menú del juego con el mando (bloque 3) ofrece además «Forzar cierre». No se sabe si larp
termina las escrituras pendientes (partidas, caché, `controls.ini`) al recibir ese mensaje, ni hay
forma de pausarlo desde fuera.

**Se pide.**
1. Documentar o garantizar que `WM_CLOSE` y `SC_CLOSE` vacían lo pendiente (caché de pipelines,
   ajustes, archivos del juego abiertos) y salen con código 0.
2. Un evento con nombre, opcional, para que un lanzador pida un cierre ordenado sin depender de la
   ventana: con `LARP_CONTROL_EVENT=<nombre>`, larp espera los eventos `<nombre>-close` y
   `<nombre>-pause`. Un pipe de control también valdría.
3. Si se pide pausa, detener la simulación y el audio, y anunciarlo en el archivo de estado
   (`"phase":"paused"`).

**Ganaría Reloaded.** «Cerrar el juego» sería seguro de verdad y «Forzar cierre» quedaría solo para
cuando larp no responde. La pausa del menú del mando dejaría de ser solo un menú encima.

**Issue (inglés):**

> **Title:** Documented graceful shutdown (and optional pause) for launchers
>
> Our launcher closes larp with `WM_SYSCOMMAND/SC_CLOSE` and kills the process tree if it has not
> exited after 10 s. Could you confirm (or make sure) that a window close flushes pending writes
> (pipeline cache, settings, open game files) and exits with 0? Optionally, a named event (or control
> pipe) such as `LARP_CONTROL_EVENT=<name>` with `<name>-close` and `<name>-pause` would let a
> launcher ask for a clean close or a pause without relying on the window, e.g. from a gamepad menu.

---

## 5. Logs estructurados y códigos de salida estables

**Hoy.** El médico de cierres (`GameTuning::diagnose`) se apoya en la tabla de códigos del README de
LarpCity:
- -2005270523: device removed;
- -1073741819: cierre en `amdxc64.dll`;
- -1073740791: GPU equivocada o VRAM agotada;
- -2147483645: falta `ttdb_graphics.ttpf`.

Ese contrato no está escrito. Los mensajes de error se leen de las líneas `Error:` de la salida.

**Se pide.**
- Fijar como contrato los códigos de salida propios de larp, con una lista en el README que no cambie
  sin avisar.
- Con `LARP_LOG_JSON=1`, además del log normal, una línea JSON por evento importante: inicio, fin de
  compilación, preset, cambio de dispositivo, error con su código.

**Ganaría Reloaded.** El médico de cierres y el informe dejarían de depender de leer texto en
inglés.

**Issue (inglés):**

> **Title:** Stable exit codes and optional JSON log lines
>
> Launchers map larp's exit codes to fixes (the README's crash table). Could those codes be treated as
> a documented contract, and could `LARP_LOG_JSON=1` add one JSON line per notable event (start,
> shader compile finished, preset, device lost, fatal error with its code) next to the normal log?

---

## 6. Los ajustes del F10 en un `.ini` legible

**Hoy.** La página de controles del F10 ya se guarda en el `controls.ini` que nombra
`LARP_CONTROLS_INI`, y Reloaded lo edita (`ControlsIni`). El resto del F10 (reescalador, frame
generation, Reflex) se guarda en los datos de larp, en un formato que el lanzador no lee. Es la misma
petición que el #154 de XSEmu.

**Se pide.** Guardar esos ajustes en un `settings.ini` (o con `LARP_SETTINGS_INI=<ruta>`), con
comentarios, que larp lea al arrancar. Así un lanzador podría tener un ajuste distinto por juego.

**Ganaría Reloaded.** Ajustes del F10 por juego en Detalles del juego, y compartibles en los códigos
de ajustes (firmados desde el bloque 3).

**Issue (inglés):**

> **Title:** Persist F10 settings in a readable ini (`LARP_SETTINGS_INI`)
>
> Controls already go to `LARP_CONTROLS_INI`, which works great for launchers. Could the other F10
> settings (upscaler, frame generation, Reflex, …) be saved the same way, to an ini named by
> `LARP_SETTINGS_INI` and read at start? Launchers could then keep them per game.

---

## Lo que no se pide

Ni partidas guardadas en cualquier punto, ni rebobinado, ni logros, ni juego en red: dependen del
núcleo de larp y quedan fuera de lo razonable. RetroAchievements tampoco da soporte a Xbox Series.
Tampoco se pide que larp conozca a Reloaded: todo lo de arriba es genérico.
