# Cambios de XSEmu Reloaded respecto a XSEmu

XSEmu Reloaded es una versión modificada de [XSEmu](https://github.com/zortos293/XSEmu) (GPL-3.0-or-later).
Base: XSEmu v0.7.1, commit `56518da0`, con XSEmu v0.7.3 fusionada (commit `78213461`, que añade el runner jaxe
al catálogo de upstream). Cambios desde el 7 de diciembre de 2026. Esta lista cumple el
aviso de modificaciones del §5a de la GPL-3.0; los créditos completos están en [CREDITOS.md](../../CREDITOS.md).

## Nombre y datos

- El programa se llama **XSEmu Reloaded** (`XSEmuReloaded.exe`). Sus datos van a
  `%LOCALAPPDATA%\XSEmuReloaded\`, separados de los de XSEmu, que no se tocan.
- El repositorio del que se buscan actualizaciones (del lanzador y de la lista de runners) se fija en
  `launcher/cmake/Repositorios.cmake` (o al compilar con `-DXSEMU_UPDATE_REPOSITORY=propietario/nombre`,
  o con la variable de entorno del mismo nombre). Mientras sea el marcador `OWNER/...` o esté vacío, el
  lanzador no consulta nada y usa la lista de runners que lleva dentro.
- La búsqueda automática de actualizaciones viene desactivada (2026-12-10) y no corre con la red en modo
  sin conexión; una instalación anterior conserva lo que tenía.

## Mod menu AlicuecanoV6 (2026-12-10)

- Viene desactivado en una instalación nueva (`<datos>\mods\preinstalled.json` lo cambia; la página
  Mods guarda la elección por juego). Una instalación que ya lo usaba (su carpeta de datos o un orden de
  mods que lo nombra) lo mantiene activado, una sola vez (`migrations/modMenuOffByDefault`).
- Llega con el lanzador desde `mods/AlicuecanoV6` (sin imágenes de terceros; su código fuente, en
  `mods/fuentes`). Si se configura un repositorio de releases
  (`XSEMU_MODMENU_REPOSITORY`, en `Repositorios.cmake`; vacío por defecto), se actualiza aparte del lanzador: `alicuecanov6-manifest.json` con versión y
  SHA-256, y `AlicuecanoV6-<versión>.zip`. Solo cuando se pulsa en Ajustes → Actualizaciones, nunca con
  un juego o un precalentamiento en marcha. Se comprueba el zip y cada archivo de `paquete.json`, se
  instala en `<datos>\mods\paquetes\AlicuecanoV6` con la versión anterior guardada como
  `AlicuecanoV6.anterior`, y cualquier fallo deja la anterior como estaba. Se usa la más nueva entre esa
  y la que trae el lanzador.

## Runners

- Solo queda **larp de LarpCity**, en sus dos variantes: `larp` (NVIDIA, v1.2.3) y `larp-amd`
  (AMD Radeon, v1.2.4-amd). Se quitaron VIctory-LITE, Darner, VIctory-SandBar, larp (paquete de
  XSEmu), larp AMD de iceboerg00 y larp GIMZZY. El runner de desarrollo con `XSEMU_EMULATOR` y los
  runners personalizados siguen.
- Nuevo campo del catálogo `tagPattern` (y `prereleases`): las versiones NVIDIA y AMD se publican en
  el mismo repositorio, y cada runner solo ofrece las suyas (`v1.2.3` frente a `v1.2.4-amd`).
- La búsqueda de actualizaciones de runners muestra las **notas de la versión** antes de instalar.
  Nunca se instala nada sin que lo pulses.
- La detección de instalaciones previas reconoce las dos variantes por su `BUILD.txt`.
- **VODKA** (2026-12-11): vuelve al catálogo como runner alternativo, `vodka`, fijado a v0.5.4
  (`vodka-win64.zip`, SHA-256 comprobado), fork de larp de skuza solo para NVIDIA GeForce RTX. Va
  marcado para NVIDIA detrás de larp, que sigue siendo el recomendado. Se ejecuta `vodka.exe` (no su
  lanzador Tauri) y, al instalarlo, se descargan los runtimes que su paquete no trae (Agility SDK,
  SDL3, DLSS, Streamline, DLSS INT8, MFG Unlocker, FSR y XeSS) con los SHA-256 que fija su autor. El
  perfil de NVIDIA es el mismo paso del lanzador, que ahora también incluye `vodka.exe`.
- **Runners de la 1.2.0** (2026-12-26): larp v1.3.1 (NVIDIA, AMD e Intel Arc), VODKA v0.9.2 y
  VODKA · AMD (`vodka-rdna`) v1.4.2. Su autor retiró las descargas de VODKA el 2026-12-25 y XSEmu dejó
  de ofrecer los dos; Reloaded los sigue instalando desde el espejo de la comunidad, con el SHA-256 de
  siempre, mientras esas copias existan.
- **Vodka Continued** (2026-12-26): runner nuevo de XSEmu, `vodka-continued`, fijado a la 1.0.2. Es la
  continuación de VODKA que hace ClemEsBot1, para NVIDIA RTX. Reloaded añade sus versiones anteriores, el
  perfil de NVIDIA con el programa del propio runner y los textos en los 13 idiomas. No se recomienda solo.

## Arreglo de NVIDIA

- El lanzador escribe él mismo el perfil del driver que larp necesita en tarjetas NVIDIA (ajuste
  `0x001ABC0F = 0x40000000`, montón de sombreadores de 1 GiB, para `game_scarlett_master.exe` y
  `larp.exe`) con la API NVAPI del driver: `XSEmuReloaded.exe --nvidia-profile check|apply|remove`.
- Antes de cada partida se comprueba (solo lectura). Si falta, se pregunta; solo si aceptas se aplica,
  y Windows pide permisos de administrador una vez. Nunca se toca una GPU que no sea NVIDIA, y nunca
  se baja un valor mayor que ya tengas.
- AMD no necesita ningún cambio de perfil del driver (las notas de LarpCity solo citan ajustes
  opcionales, que están como interruptores: Anti-Lag 2 y protección del compilador).

## Idiomas

- Sistema de traducción propio (`launcher/i18n/<código>.json`, `scripts/i18n_sync.py`) con los 13
  idiomas: es, es-mx, en, fr, de, it, pt-br, pl, ru, ja, ko, zh-hans, zh-hant.
- Ajustes → Idioma: idioma del sistema o uno de los 13; se aplica al reiniciar el lanzador.
- Todos los textos del lanzador pasan por `XT()` (1554 textos) y están traducidos al 100 % en los 12
  idiomas además del inglés. Herramientas: `scripts/i18n_wrap.py` y `scripts/i18n_wrap2.py` (marcan
  los textos visibles del código), `scripts/i18n_apply_blocks.py` y `scripts/i18n_data/*.blocks`
  (las traducciones, por bloques), y `scripts/i18n_sync.py --report` (cobertura).
- Interruptor en cada runner para abrir el menú F10 de larp en el idioma del lanzador
  (`LARP_LANGUAGE`; larp aún no tiene japonés ni coreano).

## Mod menu AlicuecanoV6

- El lanzador lleva el paquete del menú (ScriptHook VI + AlicuecanoV6, GPL-3.0) en
  `mods\AlicuecanoV6\`, copiado al compilar desde `XSEMU_MODMENU_DIR` (por defecto, `mods/AlicuecanoV6` del repositorio).
- Es un **mod preinstalado** de la página Mods (insignia «Preinstalado», sin botón de quitar), activado
  por defecto, con su interruptor y su orden de carga. Cada Jugar con larp o larp-amd lo pone junto a
  `larp.exe` y al cerrar el juego se retira (registro en `mods\applied\<juego>.json`), así que
  actualizar larp ya no lo pierde. Con otro runner se juega sin él.
- Comprueba el SHA-256 de cada archivo con `paquete.json` al ponerlo; un `xinput1_4.dll` ajeno se guarda
  como `.bak` y vuelve a su sitio. Una instalación hecha a mano se deja como está (se juega con ella).
- Sus ajustes, coches y lugares guardados (`ajustes.ini`, `garaje.txt`, `lugares.txt`, `ordenes.txt`)
  viven en `<datos del lanzador>\mods\data\AlicuecanoV6`: el lanzador se lo dice al menú con la
  variable `ALICUECANOV6_DATOS` (cambio en el `src\main.cpp` del menú, que copia los suyos la primera
  vez).
- Runners → larp: la fila del menú enlaza con Mods y ofrece «Pasar al lanzador» para una instalación a
  mano (sus archivos van a los datos del lanzador, nada se borra) o para los ajustes que quedaron en
  `app.old` tras una actualización de larp (se copian).
- Avisa si `shvi\plugins\trainer.asi` (el trainer de ejemplo) sigue ahí, porque también abre con F4.
- Código: `ModMenu`, `ModLibrary`, `ModDeploy`, `EmulatorController`; pruebas: `tst_modmenu`,
  `tst_modmenuplay`.
- `scripts/wording_sweep.py`: el nombre "ScriptHook VI" cuenta como nombre de proyecto (los créditos
  y licencias tienen que darlo) y la cabecera vendorizada `nvapi.h` no se revisa.

## Barra del juego

- Compacta y sólida, pegada al borde superior de la ventana de larp; se oculta sola a los 4 s y vuelve
  con el ratón arriba o con Ctrl+Mayús+H, con fundido. Muestra los FPS que larp pone en el título de su
  ventana y el progreso de carga de pipelines. La ayuda está en un tooltip.

## Pausa del juego

- Opcional y apagada por defecto (Ajustes → Mientras juegas → «Pausar el juego»). Añade «Pausar» al
  menú del mando (Back + Start) y a la barra del juego: congela los procesos de larp con
  NtSuspendProcess de ntdll, todos o ninguno, y nunca el propio lanzador. Se reanuda con los mismos
  botones o con «Reanudar». Antes de pausar avisa en una línea, sin diálogo, de que puede cortar el
  sonido o el juego en línea.
- El juego se reanuda siempre: al cerrar el lanzador, al detener el juego desde la pausa (primero
  reanuda, luego cierra), ante un fallo del lanzador y al llegar a la pausa máxima (Avanzado; ninguna
  por defecto).
- El tiempo en pausa no cuenta como jugado ni en los FPS ni en los tirones de la sesión.

## Lo que le faltaba al XSEmu original

- **Importar desde XSEmu** (Runners y primer arranque, en «Instalaciones encontradas»; rehecho el
  2026-12-11): una lista con un interruptor por cosa, con su tamaño y lo que va a pasar: por juego, las
  partidas, las horas, los ajustes del juego, los ajustes de larp del juego y sus otros datos; por runner,
  la caché de shaders, los controles, los ajustes del mod menu y los registros; y los ajustes generales,
  las opciones de los runners y la sincronización de partidas. Viene marcado lo que no pisa nada. **Nunca
  sobrescribe**: lo de aquí se queda como está y, si el de XSEmu es distinto, se guarda aparte en
  `<datos>\xsemu-import\<fecha>\XSEmu\...` (también `settings.ini` tal como estaba); los ajustes solo
  rellenan lo que aquí no está puesto. Cada partida de XSEmu se guarda en un zip con la fecha y hora en
  que se guardó (`<Juego> - 2026-12-10 23-41.zip`, en la carpeta `XSEmu original`), visible y
  restaurable desde la página Partidas; la que aquí no existe además se coloca, tras copiar las de aquí.
  Las horas de XSEmu **se suman** a las de aquí y se apunta cuántas se trajeron (`xsemuSeconds`), así
  que importar otra vez solo suma lo jugado desde entonces; si los dos tienen horas y nunca se importaron,
  se pregunta (sin marcar). Se hacen primero los ajustes y las horas, la caché la última, y un fallo en una
  cosa no impide las demás. XSEmu solo se lee. Código: `XsemuImport`, `XsemuImportDialog`.
  Antes las horas se perdían: se quedaba el mayor de los dos valores en vez de sumarlos, se procesaban
  al final (tras copiar la caché, así que un error o cerrar el diálogo las dejaba sin importar) y un
  valor JSON sin comillas en `settings.ini` se leía como vacío.
- **Copias de partidas** (rehechas el 2026-12-11): cada copia es un `.zip` con el juego y la fecha y hora
  en el nombre (`<Juego> - 2026-12-11 18-05.zip`) y un `.json` al lado, en
  `<datos del lanzador>\save-snapshots\<juego>\<runner>`. Se hace una antes de cada sesión, al importar,
  antes de desinstalar y antes de restaurar (así una restauración se puede deshacer). Cada zip se
  comprueba por SHA-256 al escribirlo y antes de restaurarlo; uno dañado no se restaura. Se guardan las
  últimas que diga Ajustes (10 por defecto) y nunca se borra la única copia ni las etiquetadas o las de
  XSEmu. Las copias antiguas en carpetas se convierten en zip una vez, sin borrar las carpetas
  (`migrated.json`). La página Partidas muestra fecha y hora de cada una, el nombre del zip y «Abrir
  carpeta». Código: `SaveSnapshots`, `SaveZip`.
- **Caché de larp** (Runners → larp → Caché): tamaño, «Hacer copia» (en `cache-backups`, comprobada por
  hash, con la GPU y el driver con que se hizo), «Restaurar copia» y «Vaciar» (con confirmación). Avisa
  de que los pipelines solo sirven con la misma GPU y driver. Código: `CacheTools`.
- **Aviso de cambio de driver**: el lanzador lee la versión del driver (DXGI; la de NVIDIA, como
  566.36) y, si cambia, avisa en la tarjeta de larp de que se recompilarán los pipelines y vuelve a
  comprobar el perfil NVIDIA de larp. Código: `HardwareInfo::driverVersion`, `CacheTools::driverChanged`.
- **Cierres** (ficha del juego): el registro de larp (`crashes.log`, agrupado por tipo), los registros
  de cierre del juego (`temp\*.crash.log`, con su fecha y tiempo de juego) y los volcados `.dmp`, con
  «Limpiar volcados», que manda los viejos a la Papelera (se queda el más reciente). Código:
  `RunnerReports`.
- **Resumen de rendimiento** (ficha del juego → Última partida): FPS medios, FPS en el 1 % más lento y
  bajones, leídos cada segundo del título de la ventana de larp, y los parones que larp anotó en
  `stalls.log` durante la sesión.

## Funciones del informe, bloque 1

- **Médico de cierres** (ficha del juego → Cierres): con el código de salida de la última partida
  explica la causa según la tabla de LarpCity y ofrece un remedio que se puede deshacer: dispositivo
  gráfico perdido (0x887A0005) → perfil NVIDIA y Series S en tarjetas de 12 GB o menos; violación de
  acceso en AMD (0xC0000005) → larp-amd con su protección del compilador y vaciar la caché (tras copia);
  GPU equivocada o VRAM agotada (0xC0000409) → presupuesto de streaming 2000 y 512 MB de texturas;
  falta `ttdb_graphics.ttpf` (0x80000003) → comprueba el archivo. «Aplicar el remedio» cambia los
  ajustes por juego y apunta lo que había; «Deshacer el remedio» lo devuelve, salvo lo que hayas
  cambiado tú después. Código: `GameTuning`.
- **Asistente de memoria** (ficha del juego → Ajustes por juego): según la VRAM propone Series S, 512 MB
  para texturas (`LARP_KEPT_MIPS_MB`) y, con 8 GB o menos, el presupuesto de streaming bajo; se aplica y
  se deshace con un botón.
- **Variables avanzadas de larp** (ficha del juego, sección «larp: variables avanzadas», tras los
  ajustes normales): precarga (`LARP_PRELOAD`), conservar pipelines (`LARP_KEEP_GRAPHICS_PIPELINES`),
  memoria de texturas (`LARP_KEPT_MIPS_MB`), controles (`LARP_CONTROLS`), cámara con ratón
  (`LARP_MOUSE_CAMERA`), iconos de botones (`LARP_PROMPTS`), backend de generación de fotogramas
  (`LARP_FG_BACKEND`, NVIDIA) y, en larp-amd, `LARP_COMPILER_GUARD`, `LARP_HEAP_FIRST_LANE` y
  `LARP_NO_LIVE_QUADS`. Salen del catálogo (`"advanced": true` en `runners/catalog.json`), así que una
  variable nueva es solo una entrada más.
- **Coste de caché al actualizar larp**: la ventana de actualización lee «Cache: NONE / PARTIAL / FULL»
  de las notas de la versión y avisa si recompilará los sombreados.
- **Pantalla despierta** (Ajustes → Mientras juegas, activado por defecto): mientras corre un juego,
  ni la pantalla se apaga ni el PC se suspende (`SetThreadExecutionState`); se quita al salir.
- **Comprobación de `ttdb_graphics.ttpf`**: antes de jugar, si el juego tiene ese archivo y no mide
  exactamente 34.411.776 bytes, Jugar no arranca y explica por qué (un juego sin el archivo no se toca).
- **Perfil NVIDIA al desinstalar**: desinstalar larp quita también su perfil del driver NVIDIA, salvo
  que otro runner instalado lo siga usando.
- **Discord Rich Presence** (Ajustes → Mientras juegas, desactivado por defecto): por la conexión local
  de la propia aplicación de Discord, sin SDK ni descargas. Código: `DiscordPresence`.
  - **Discreto**: solo el nombre del juego, el tiempo jugado y la portada. Sin imagen pequeña, sin
    botones y sin mencionar el lanzador, el emulador ni el runner.
  - **Sin configurar nada**: usa la aplicación de Discord integrada (`DiscordPresence::kBuiltInClientId`,
    «Partida»). En Ajustes solo se ve el interruptor; el ID de una aplicación propia y la imagen de
    portada de reserva van plegados en «Avanzado».
  - **Una aplicación por juego**: un juego con aplicación propia en Discord se conecta con ella, y
    sus amigos ven su nombre en «Jugando a …»; cualquier otro, con la general.
    - La tabla (`DiscordPresence::appIdForGame`) guarda el SHA-256 del `titleId` del juego, nunca su
      nombre ni su identificador.
    - El ID propio de Avanzado manda sobre las dos, salvo si coincide con uno de los que trae el
      lanzador: entonces cuenta como vacío.
    - Una migración única borra el ID propio si era el de la aplicación general (se había escrito a
      mano antes de integrarla), y el campo de Avanzado sale vacío.
    - Cambiar de juego entre partidas cierra la conexión y la abre con el ID nuevo; durante una
      partida, nunca.
    - La actividad tiene la misma forma que manda discord-rpc (la librería de RPCS3): `details`,
      `timestamps.start` en segundos, `assets` e `instance: false`; ya no lleva `status_display_type`.
  - **Reconexión silenciosa**: si Discord no está al pulsar Jugar, se abre después, se reinicia o
    cierra la conexión, un temporizador lo vuelve a intentar cada 45 s mientras dure la partida. Nada
    por fotograma ni esperas en el hilo de la interfaz (una tubería ocupada se salta, no se espera).
    Al terminar se limpia la actividad y se para el temporizador.
  - **Ofrecimiento único**: sigue desactivado por defecto. La primera vez que se pulsa Jugar con
    Discord abierto (existe alguna tubería `discord-ipc-N`; se mira sin conectarse), el recuadro
    «Ahora jugando» de la Biblioteca muestra una línea no modal: «¿Mostrar en Discord a qué juegas?»
    con Sí / No. Sí lo activa ya para esa partida. No se vuelve a preguntar nunca
    (`play/discordOffered`); el interruptor de Ajustes sigue ahí.
  - **Portada**: la dirección https de la imagen de SteamGridDB que ya muestra el lanzador (guardada
    en `covers\index.json`). Sin dirección pública (portada propia o ninguna), el recurso que se ponga
    en Avanzado, o ninguna imagen. Solo sale la dirección pública (https, sin consulta ni usuario), y
    solo hacia la aplicación de Discord local.

## Funciones del informe, bloque 2

- **Actualizador de larp con canales** (Runners → Canal de actualizaciones): Estable, «Candidatas a
  versión» o «Todas las preversiones», por runner (`channels` en el catálogo). larp y larp-amd tienen
  `requireSha256`: solo se ofrece una versión que publique su SHA-256. Si la versión trae el archivo
  `UPDATE` además del `FULL`, se aplica el pequeño sobre una copia de la instalación (comprobada por
  SHA-256) y, si algo falla, se descarga el completo. Las versiones rotas siguen el mecanismo que ya
  existía (`brokenVersions` en el catálogo: Jugar se niega a lanzarlas). Código: `RunnerUpdate`,
  `RunnerInstall::layUpdate`.
- **Historial de partidas con etiquetas y carpeta en la nube** (Partidas → Historial de partidas;
  Ajustes → Partidas → Historial): «Copiar ahora», etiqueta por copia y «Conservarla sea cual sea el
  límite» (no se borra al podar), copias guardadas por juego (5, 10, 20 o 50) y una carpeta en la nube
  (OneDrive, Dropbox…) a la que va cada copia; en otro PC, «Traer de la carpeta en la nube» las
  recupera apuntando a su propia carpeta de partidas. Nunca se toca `data\` sin copia previa.
  Código: `SaveSnapshots`.
- **Primera ejecución por etapas**: el paso Consola muestra ahora «Este PC»: Windows y su compilación,
  la GPU y qué larp le va, el driver, la VRAM con el consejo del asistente de memoria, la RAM y los
  mandos conectados (XInput). Código: `PcCheck`.
- **Editor de `controls.ini`** (Runners → larp → Editar controles…): todas las teclas del
  `controls.example.ini` de larp con su ayuda, para todos los juegos o para uno (ajuste nuevo
  «Archivo de controles» = `LARP_CONTROLS_INI` → `controls-<id>.ini`, creado a partir del común la
  primera vez). Conserva comentarios y guarda el anterior como `controls.ini.bak`. Código:
  `ControlsIni`, `pages/ControlsDialog`.
- **Añadir a Steam** (ficha del juego → ⋯): escribe un acceso directo en `shortcuts.vdf` (VDF binario)
  que abre el lanzador con `--play <id>`, con portada, fondo y logo en `config\grid`. Solo con Steam
  cerrado y tras confirmar; el archivo anterior queda como `shortcuts.vdf.xsemu.bak`. Código:
  `SteamShortcuts`; `--play` en `main.cpp`.
- **Scripts antes y después de jugar** (Ajustes → Mientras juegas → Scripts, y por juego en ⋯ →
  Scripts de este juego): un `.ps1`, `.cmd`, `.bat`, `.exe` o `.sh` que se ejecuta junto al juego al
  arrancar y al terminar, sin retrasarlo, con `XSEMU_EVENT`, `XSEMU_TITLE_ID`, `XSEMU_GAME`,
  `XSEMU_GAME_NAME`, `XSEMU_RUNNER`, `XSEMU_PID`, `XSEMU_MODS` (y `XSEMU_EXIT_CODE` al terminar); su
  salida va a `launcher.log` y se detiene a los dos minutos con sus procesos hijos. Los códigos de
  ajustes compartidos no llevan scripts. Código: `SessionScripts`.
- **Informar de un problema a LarpCity** (ficha del juego → ⋯, con larp o larp-amd): copia al
  portapapeles un bloque con la versión de larp, GPU, VRAM, driver, CPU, RAM, SO, consola, variables
  `LARP_*`, mods y el último código de salida; crea un ZIP con los registros de texto (sin la carpeta
  ni el nombre del usuario, sin volcados) y, si se pide, el paquete de `larp.exe zip-logs`. No se
  envía nada: abre la página de incidencias sin datos en la URL. Código: `BugReport`.

## Funciones del informe, bloque 3

- **Modo TV** (barra lateral → Modo TV, o Ajustes → Accesibilidad → Empezar en modo TV): la biblioteca
  a pantalla completa con portadas grandes. Cruceta o stick izquierdo para moverse, A para jugar, B para
  salir (flechas, Intro y Escape con teclado). Al terminar una partida lanzada desde aquí, se vuelve al
  modo TV. Los mandos solo se leen (cada 60 ms) mientras está abierto. Código: `GamepadInput`,
  `shell/TvMode`.
- **Menú del juego con el mando** (Ajustes → Mientras juegas → Mando, activado por defecto): Vista y Menú
  (Back y Start) mantenidos un segundo durante una partida abren una ventana encima del juego con
  «Volver al juego», «Cerrar el juego» (el cierre ordenado del runner) y «Forzar cierre» (termina el
  árbol de procesos ya). Durante la partida los mandos se leen diez veces por segundo, nada por
  fotograma. Código: `GamepadInput`, `shell/PauseMenu`, `EmulatorController::forceStop`.
- **Presupuesto de VRAM que aprende** (Ajustes → Mientras juegas → Memoria, desactivado por defecto):
  después de cada sesión con larp, un juego que se atascó mucho (3 o más atascos por minuto en
  `stalls.log`) o que acabó por falta de memoria de vídeo sube un paso: 1) texturas retenidas 1024 MB;
  2) 512 MB y presupuesto de streaming; 3) además, consola Series S. Tres buenas sesiones seguidas
  (10 minutos o más, sin fallos y menos de 0,5 atascos por minuto) bajan un paso. Cada paso es un
  cambio de `GameTuning` (`tuning/adaptive`) que se ve en Detalles del juego y se puede deshacer; el
  historial (10 sesiones por juego) está en `<datos>\sessions\<id>.json`. Código: `SessionLearning`.
- **Tiempo de recompilación estimado**: en la ventana de actualización de un runner, si la versión
  dice «Cache: PARTIAL/FULL», se añade cuánto ha tardado en este PC un precalentamiento completo
  (pipelines contados ÷ velocidad mediana de los precalentamientos hechos). Código:
  `SessionLearning::warmupSeconds`, `RunnerUi`.
- **Sesión reversible** (Detalles del juego → Fallos → «Volver a antes de la última sesión»): antes de
  cada Jugar se anota cómo estaba el juego (sus ajustes por juego, sus mods, cuáles están activos y su
  orden, y la copia de partidas de esa sesión) en `<datos>\sessions\<id>.checkpoint.json`. Al
  volver, las partidas actuales se copian antes al historial, así que también se puede deshacer. El
  perfil del controlador NVIDIA no se toca. Código: `SessionCheckpoint`.
- **Problemas conocidos de tu GPU** (Runners → larp → «Buscar problemas conocidos»): busca en las
  incidencias abiertas de larp en GitHub el modelo de la tarjeta («RTX 3060 Ti»; en AMD sin modelo,
  la etiqueta `amd`). Solo se envía el modelo, y solo al pulsar el botón. Código: `KnownIssues`,
  `pages/KnownIssuesDialog`.
- **Presets de la comunidad firmados** (Compartir ajustes → «Firmar el código»): una segunda línea
  `XSEMU-SIG:` con una firma ECDSA P-256 hecha con CNG de Windows (`bcrypt.dll`, sin librerías nuevas)
  y una clave propia de cada lanzador (`<datos>\signing\key.bin`). Al importar se ve si el código
  está sin firmar, firmado por una clave de confianza o por una desconocida (con «Confiar en esta
  clave» y su huella); un código cambiado después de firmarlo se rechaza. Los archivos
  `.xsemu-settings` no se firman. Código: `PresetSigning`.
- **Accesibilidad** (Ajustes → Accesibilidad): tamaño del texto (100, 125 o 150 %), menos animaciones
  (o el ajuste «Efectos de animación» de Windows) y empezar en modo TV. Los dos primeros se aplican al
  volver a abrir el lanzador. Nombres accesibles en los controles nuevos. Código: `Theme::setTextScale`,
  `pages/settings/AccessibilitySection`.

## Desinstalar y actualizar runners

- Desinstalar quita solo el programa y conserva las partidas, los ajustes del juego, la caché y los
  controles; pide confirmación, y borrar también los datos es una opción aparte que antes copia las
  partidas al historial (`RunnerManager::uninstall`, `UninstallData`).
- Arreglada la actualización con el archivo UPDATE de LarpCity, que siempre fallaba en Windows.
- Los interruptores experimentales de larp (desbloqueo de MFG, precarga, conservar todos los
  pipelines) llevan un aviso; el doctor de cierres los nombra si el juego se cerró enseguida o se
  colgó con ellos encendidos y ofrece apagarlos para ese juego; el informe de errores los lista
  (`GameTuning::addRiskyOptions`).
- Las versiones nuevas de larp (v1.2.5, v1.2.6-rc.2, v1.3.0-rc.1) se instalan y actualizan con el
  mismo formato de versión, SHA-256 y archivo UPDATE (`Larp\` arriba). Las preversiones solo se
  ofrecen en el canal «Release candidates» que elige el jugador. El aviso de caché entiende la nueva
  forma de las notas («Shader cache impact», «Shader translation: FULL, once» en v1.3.0).

## Mods con larp

- El lanzador compara los mods del juego con el cargador propio de larp (`apps/larp/src/mods.rs`) y
  avisa sin bloquear (`ModDeploy::loaderWarnings`):
  - un plugin con el mismo nombre que otro de `Larp\bin\mods`, que larp salta;
  - DLL o .asi en `%LOCALAPPDATA%\larp\mods`, que larp carga en todos los juegos;
  - un `winmm.dll` o `MFGUnlocker.dll` con el desbloqueo de MFG encendido;
  - plugins de ViceHook con un larp anterior a v1.2.6.
- Cada sesión guarda qué cargó larp (mod menu, plugins, `winmm.dll` junto a larp.exe, `bin\mods` y la
  carpeta global); el doctor de cierres lo enseña y el informe de errores lo lista
  (`ModDeploy::larpLoads`).
- La tarjeta de Mods dice que un cambio con el juego abierto vale para el próximo Jugar: los archivos
  de la partida en curso no se tocan.
- Arreglado: si la carpeta del runner se borraba y se volvía a crear (desinstalar, reinstalar) con
  plugins puestos, deshacerlos fallaba siempre y Jugar quedaba bloqueado; ahora el archivo del
  jugador vuelve a su sitio.

## Una sola fuente para los ajustes de larp

- Los ajustes que larp guarda en sus propios archivos del juego (`data\<TitleId>\settings.ini` y
  `menu_style.ini`) se escriben ahí al pulsar Jugar, con el juego cerrado, y ya no van por variables de
  entorno, que ganaban al archivo y al menú F10. Qué variable es qué clave, por versión de larp, sale del
  código de larp (`scripts/gen_larp_settings_map.py` → `runners/larp-settings-map.json`). El editor
  respeta el formato de larp: comentarios, orden, comentario al final de la línea, UTF-16 y finales de
  línea; antes de escribir deja un `.bak`.
- Al cerrar la partida, lo cambiado en el F10 pasa a ser la elección del juego en el lanzador, y el
  siguiente Jugar escribe lo mismo. Lo cambiado en el lanzador con el juego abierto no se pisa: vale para
  el siguiente Jugar. La ficha del juego lee los archivos al abrirse y marca «También se cambia en el
  menú F10».
- Con una versión de larp que no está en el mapa, sin el archivo todavía (larp lo crea en su primer
  arranque) o con el archivo de solo lectura, todo sigue por entorno como antes, con una nota en el
  registro.
- La primera vez por juego se hace una migración única: copia `*.antes-sincronizar.bak` de los dos
  archivos, lo que antes llegaba por entorno pasa a ser la elección del juego y, donde no llegaba nada,
  se queda el valor del archivo. `LARP_FRAME_RATE=60`, `LARP_PROMPTS=auto` y `LARP_DS_TRIGGERS=1` salen
  del entorno base de larp y larp-amd: la migración los escribe en el archivo, y siguen yendo por entorno
  donde el archivo no los tiene (sin migrar, versión desconocida, sin archivo). La ficha lo avisa con
  «Deshacer» y «Entendido». Deshacer devuelve los archivos y las elecciones, y ese juego sigue por
  entorno como antes; un enlace en la ficha lo reactiva desde el siguiente Jugar.
- Las copias de partida antes de cada sesión guardan también `settings.ini` y `menu_style.ini`, y
  restaurarlas los devuelve. Las copias antiguas, sin ellos, se restauran igual.

## El lanzador se aparta mientras juegas

- Mientras larp o larp-amd juegan en su propia ventana, el lanzador baja su prioridad a «por debajo de
  lo normal», pide a Windows el modo de eficiencia (EcoQoS) y devuelve la memoria que no va a usar. Al
  acabar la partida vuelve a la prioridad que tenía. Con XSEmu Core no cambia nada: su vista va dentro
  del lanzador.
- Durante la partida no hay animaciones: el punto que «respira» se queda quieto y las transiciones van
  directas. La Biblioteca, la ficha del juego, el Calentamiento y la barra lateral no se repintan con
  cada dato de la partida mientras estás en el juego: se ponen al día de una vez al volver al lanzador o
  al acabar.
- La barra flotante ya no aparece sola cuando el juego pasa al frente: sale con el ratón arriba del todo
  de la ventana del juego o con Ctrl+Shift+H. Solo vigila mientras hay partida y solo lee el título del
  juego mientras se ve.
- Medido con una partida de prueba: el lanzador entero gasta menos del 0,5 % de un núcleo mientras se
  juega.

## Qué ha pasado en la última partida

- Al acabar una partida de larp o larp-amd, el lanzador lee lo que dejaron larp, el juego y los mods
  en esa sesión, y solo lo de esa sesión: la entrada nueva del registro de cuelgues del juego,
  `play.log` (el heap de shaders de NVIDIA y si el dispositivo gráfico se perdió) y la última acción
  del mod menu. Lo junta con la memoria de vídeo que usó el juego (el contador de Windows, cada 2 s),
  la memoria libre más baja del PC, los mods cargados y los interruptores experimentales activos, y lo
  guarda como informe en `sessions\<id>.report.json` de los datos del lanzador. El anterior se guarda
  como `.report.prev.json`.
- Un clasificador con reglas en `runners/diagnosis-rules.json` da la causa probable: la tarjeta gráfica
  perdida, sin memoria de vídeo o de sistema, el mod menu u otro mod, un interruptor experimental, el
  código del juego, larp mismo, el archivo gráfico del juego, o una salida limpia. Cada regla dice si
  es segura o posible y de dónde sale.
- En la ficha del juego, la tarjeta de cuelgues pasa a «Qué ha pasado»: cómo terminó, la causa, la
  evidencia y qué probar. Los remedios que cambian ajustes son los del médico de cuelgues, y se pueden
  deshacer. «Guardar informe» hace el ZIP de los registros, ahora con el informe de la sesión dentro.
  No se envía nada.

## Analizar mi equipo

- La ficha de un juego de larp tiene la fila «Este PC» con el botón «Analizar mi equipo». El
  análisis lee, sin cambiar nada: el monitor (resolución, frecuencia y HDR), la CPU (núcleos e
  hilos), la velocidad real de la memoria frente a la nominal (si va por debajo, avisa de XMP o EXPO
  en la BIOS), los discos del juego y de la caché (SSD o disco duro y espacio libre), el plan de
  energía, el modo de juego de Windows, la programación de GPU acelerada por hardware y si el perfil
  NVIDIA de larp está aplicado, con su heap de shaders.
- Se guarda en `pcscan.json` de los datos del lanzador. Al abrir la ficha o el inicio rápido se
  comprueba en segundo plano si el PC cambió (GPU, controlador, memoria o monitor) y solo entonces
  se vuelve a leer. Nunca durante una partida, y cada lectura tiene un tope de tiempo: lo que no
  responde se queda como desconocido. En este PC tarda unos 0,2 s.
- Lo que Windows no da sin SDKs de terceros (VRR o G-SYNC) no se muestra.

## Ajustes propuestos y registro de cambios

- Debajo de «Analizar mi equipo», «Reloaded ha analizado tu PC» propone cambios para el juego según
  el análisis, la GPU, la memoria, los interruptores del runner y las dos últimas partidas: perfil
  NVIDIA sin aplicar, consola y memoria de texturas con poca VRAM, resolución por encima del monitor,
  conservar pipelines o precarga con poca RAM, desbloqueo MFG sin NVIDIA, un límite de FPS que el PC
  no sostiene (60 → 40 → 30 según el 1 % low), HDR (solo Máxima calidad) y ocultar la barra encima del
  juego. Lo demás (RAM sin XMP/EXPO, plan de ahorro, poco espacio, disco duro, modo de juego, HAGS)
  solo se explica.
- Cada línea dice «de → a», el porqué, el riesgo, la certeza y la fuente; las recomendadas vienen
  marcadas. Perfiles Recomendado, Estable, Equilibrado y Máxima calidad; «Mostrar todas»; «Aplicar lo
  marcado», «Ahora no» y «No volver a proponer esta» (vuelve a salir si la regla cambia de revisión).
  Nada se aplica sin pulsar.
- Las reglas están en `runners/tuning-rules.json` (con esquema y `scripts/check_tuning_rules.py`),
  incorporadas en el ejecutable; no se descargan.
- Registro de cambios en `tuning-log.json` de los datos del lanzador: «Volver a como estaba» por
  cambio y «Volver todo a como estaba» por lote, solo donde el valor sigue siendo el que puso el
  lanzador. El perfil NVIDIA se aplica y se quita con su propio paso (Windows pide permiso).
- La fila «Este PC» dice cuántos cambios hay sugeridos.

## Diagnóstico profundo

- Tras un cierre sin causa clara, o tras atascos en dos partidas seguidas con larp, la tarjeta «Qué
  pasó» ofrece «Diagnosticar la próxima sesión», con su coste dicho antes (≈1 % de CPU y un informe
  más grande). Vale para una sola sesión y se apaga solo; se puede cancelar, y «Ahora no» no vuelve a
  preguntar por ese mismo informe.
- Esa sesión lleva `LARP_D3D12_DRED=1` (el detalle de larp de una tarjeta gráfica perdida), lee la
  memoria de vídeo cada segundo (en vez de cada 2 s) y, si Windows lo permite, mide cómo llegan los
  fotogramas a la pantalla (pantalla completa exclusiva, volteo independiente, compuesto por Windows,
  copiado al escritorio) con los eventos de presentación de Windows, sin programas externos. El
  informe guarda un bloque `deep` y la tarjeta lo explica. `LARP_LOG` no se toca: sus valores no
  están documentados y podría costar rendimiento.
- Esa medición necesita que la cuenta esté en el grupo de Windows «Usuarios del registro de
  rendimiento». La primera vez se explica el cambio (permanente, deja leer los datos de rendimiento
  del sistema, vale desde el próximo inicio de sesión) y se pide con un solo aviso de Windows. Queda
  en el registro de cambios con «Volver a como estaba», que saca la cuenta del grupo (también con
  aviso). Sin él el diagnóstico se hace igual, sin esa medición.
- El mod menu AlicuecanoV6 escribe en su registro una línea corta por cada acción del jugador
  (`accion: <opción> = <valor>`), justo antes de hacerla, una sola vez aunque se mantenga la tecla y
  sin poder cerrar nada si falla. «Qué pasó» nombra la última si el juego se cerró. Se apaga con
  `registro_acciones 0` en `ajustes.ini` del menú.

## Partidas en la nube, primera ejecución y accesibilidad

- **Conflictos de la carpeta en la nube** (Partidas → Historial de partidas): cada copia que va a la
  carpeta en la nube lleva el nombre del PC que la hizo. Si otro PC jugó después que este, la lista lo
  dice y propone restaurar su copia; si los dos jugaron desde la última copia común lo marca como
  conflicto, sin elegir por el jugador ni sobrescribir nada: se trae una copia solo a mano, y antes se
  copia lo que hay. Sigue apagado hasta que se elige una carpeta. Código: `SaveSnapshots::cloudNotices`.
- **Inicio rápido que se retoma**: cada paso guarda lo elegido (consola, sin conexión) y, si el
  lanzador se cierra a medias, vuelve a abrir en el mismo paso con lo elegido. «Omitir por ahora» y
  «Terminar» lo dan por hecho. Los pasos que instalan algo siguen con su botón de reintentar.
- **Alto contraste** (Ajustes → Accesibilidad): texto más oscuro sobre claro y más claro sobre oscuro
  (7:1 o más), bordes más firmes (3:1) y un anillo de foco más grueso; se aplica al momento.
- **Nombres para lectores de pantalla**: los botones que solo llevan icono toman su nombre accesible
  de su descripción emergente, y cada control de Ajustes lleva como nombre el título de su fila y
  como descripción su ayuda.

## NVIDIA Streamline para larp

- larp necesita NVIDIA Streamline para su generación de fotogramas con Streamline
  (`LARP_FG_BACKEND=streamline`) y para el desbloqueo de MFG, pero su paquete no lo trae.
- **Cuándo se ofrece**: Detalles del juego lo ofrece en una línea («Necesita NVIDIA Streamline
  (263 MB, de NVIDIA). ¿Descargar?») solo si se cumplen tres cosas: la gráfica es de NVIDIA, el
  juego tiene uno de esos dos ajustes activos y la copia de larp todavía no lo tiene. Si dices «Ahora
  no», la línea se va. Mientras el juego está abierto no se descarga.
- **Qué se descarga**: el SDK oficial (github.com/NVIDIA-RTX/Streamline, v2.14.16, licencia MIT),
  fijado en el catálogo (`streamline` en larp: dirección, tamaño y SHA-256). Si el archivo es más
  grande, o su SHA-256 no coincide, se descarta.
- **Qué se instala**: del zip solo se sacan las 5 DLL de producción x64 (`sl.interposer`, `sl.common`,
  `sl.dlss_g`, `sl.reflex`, `sl.pcl`), la licencia MIT (como `LICENSE.txt`) y las licencias de NVIDIA
  que van junto a esas DLL. Van a `<carpeta de larp.exe>\streamline\`.
  - Antes de ponerlas en su sitio se comprueba que `sl.interposer.dll` esté firmado por NVIDIA
    (WinVerifyTrust).
  - El zip se borra al acabar, haya ido bien o no.
- **Al actualizar larp** (y al volver a una versión anterior o reconstruirla), la carpeta se copia a
  la nueva versión, comprobada por SHA-256.
- Código: `Streamline`. Pruebas: `tst_streamline`, `streamlineOfferedOnNvidiaOnly` (`tst_whathappened`)
  y la actualización en `tst_runnerfix`.

## Actualizaciones del lanzador

- "Actualizar" abre primero un diálogo con las notas de la versión y el enlace a su página; solo se
  instala con "Instalar la actualización".

## Más fácil de descubrir y de usar sin ratón

- **Ofertas de una línea**: una función que no se ve se ofrece una sola vez, en su momento, en una
  línea dentro de la página con «Sí» y «No, gracias» (`widgets/OfferLine`), nunca en un diálogo.
  - Con un mando conectado, la Biblioteca ofrece el modo TV.
  - Con OneDrive en el PC y sin carpeta en la nube, el historial de partidas ofrece usar OneDrive.
    Sigue desactivado hasta que se dice que sí.
  - Con Google Drive para escritorio, lo mismo con «Mi unidad» (`core/CloudFolders`), de una en una:
    la línea de Google solo sale cuando no sale la de OneDrive (después de un «No, gracias» a
    OneDrive, o sin OneDrive). Se busca sin red y solo al dibujar la página: una unidad fija
    llamada «Google Drive» con «Mi unidad» en cualquiera de sus idiomas (o la única carpeta que no
    sea «Unidades compartidas» ni «Otros ordenadores»), y si no, las rutas de
    `HKCU\Software\Google\DriveFS\PerAccountPreferences` (unidad montada o carpeta reflejada). Si
    no hay nada fiable, no se ofrece. Al aceptar se crea `<Mi unidad>\XSEmu Reloaded` y pasa a ser
    la carpeta en la nube.
- **Menos avisos**: «Añadir a Steam» muestra el resultado en el mismo diálogo, no en un segundo.
- **Teclado y lector de pantalla**:
  - El anillo de foco es el mismo en todos los controles (`Theme::focusPen`), más grueso en alto
    contraste.
  - Las tarjetas de elección se alcanzan con Tab y se leen con su descripción.
  - El selector segmentado se lee como un desplegable con su valor.
  - El buscador tiene nombre.
  - El elemento activo de la barra lateral también muestra el foco.

## Fusión con XSEmu v0.7.3

- Se fusionó XSEmu upstream hasta `78213461` (v0.7.3 más el runner jaxe en su catálogo). Entra lo que
  no depende de qué runners haya: los **términos de cada runner** (`terms` en el catálogo, que hay que
  aceptar antes de instalar, actualizar o adoptar; la fila «Términos» en Runners), los `fetches` de los
  paquetes, la lectura de `readSetting` y las carpetas de partidas de otros runners en AppData y
  LocalAppData para importar partidas. Los textos nuevos de upstream se traducen como los demás.
- El catálogo sigue siendo solo larp de LarpCity, ahora con sus términos (larp, shaders de reemplazo,
  Agility SDK, DLSS, FidelityFX, runtime de VC++, Streamline y D3DCompiler). Los runners que upstream
  añadió (Clancy, VODKA, jaxe, larp Community 1.3.0 y su versión AMD, GIMZZY 4.0.0) no se incorporan.

## Series X equilibrada

- XSEmu Core se pensó para Series S (su perfil Series X solo amplía la memoria, 10.208 MiB frente a
  7.998, y conserva la GPU de Lockhart) y upstream lo dio por descontinuado el 7-12-2026. Con larp la
  consola es su propio `--console series-x`.
- Nuevo interruptor **Ajustes → Consola → Adaptar Series X a este PC** (activado). Antes de cada
  partida como Series X el lanzador ajusta, por juego y de forma reversible, solo ajustes reales de
  larp según la memoria de vídeo y la RAM: hasta 2560x1440 y 512 MB de texturas con 12 GB o menos,
  hasta 1920x1080 y el presupuesto de streaming bajo con 8 GB, y precarga y «conservar todos los
  pipelines» desactivados si falta RAM. Nunca por encima del monitor (si «Analizar mi equipo» lo
  conoce). Un valor que elijas tú se respeta; volver a Series S o apagar el interruptor lo deshace.
- «Analizar mi equipo» propone, para un juego en Series X con 12 GB o menos, quedarse en Series X a
  una resolución que quepa (perfiles Equilibrado y Calidad); pasar a Series S queda en el perfil Estable.
- Los textos de la consola ya no hablan de XSEmu Core ni piden 64 GB para Series X.

## Aspecto

- Paleta roja, negra y gris (claro y oscuro); logotipo en rojo.
- Icono del programa (`assets/logo/XSEmu.ico`) en rojo, generado por `scripts/make_icon.py` a partir
  del logotipo.

## Publicación

- El programa y los archivos de publicación se llaman `XSEmuReloaded` (zip de Windows, AppImage,
  workflows), y la autoactualización busca `XSEmuReloaded.exe` dentro del zip.
- El zip lleva `mods\AlicuecanoV6` (desde `mods/AlicuecanoV6` del repositorio, sin imágenes de
  terceros), comprobado contra su `paquete.json`, y el manifiesto lo anota (`modMenu`). Cada release
  adjunta además el código fuente del menú y el de ScriptHook VI con sus cambios (`mods/fuentes/*.zip`).

## Limpieza

- `RunnerDetect.cpp` y `DevLever.cpp` ya no tienen código de los runners quitados; la búsqueda de
  partidas de runners antiguos se mantiene para poder recuperarlas.

## Errores corregidos

Ver [INFORME.md](INFORME.md).
