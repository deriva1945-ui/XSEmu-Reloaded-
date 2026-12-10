# Informe de la primera sesión de XSEmu Reloaded (7–8 de diciembre de 2026)

Base: XSEmu v0.7.1 (`56518da0`), que es la última versión publicada. La v0.7.1 solo arregla la
AppImage de Linux; las novedades de verdad (lanzador en Linux, orígenes de los runners, GIMZZY 3.0.0,
arreglo del botón Quitar) llegaron en la v0.7.0 y ya están en la base.

## Hecho

| Objetivo | Estado |
|---|---|
| Licencia y créditos | `LICENSE` (GPL-3.0-or-later) sin tocar, `CREDITOS.md` con todos los autores, aviso de modificaciones (§5a) en `docs/reloaded/CAMBIOS.md` y al principio del `README.md`; `THIRD_PARTY.md` actualizado (NVAPI, LarpCity NVIDIA y AMD). |
| Solo larp (NVIDIA y AMD) | `runners/catalog.json` con `larp` (v1.2.3) y `larp-amd` (v1.2.4-amd). Los demás runners, fuera. |
| Actualizaciones manuales | El lanzador y los runners solo **avisan**; muestran las notas de la versión y se instalan solo si pulsas el botón. La lista de runners y las actualizaciones del lanzador salen del repositorio de XSEmu Reloaded, que aún hay que fijar (ver Pendiente). |
| 13 idiomas | Sistema de traducción y selector en Ajustes → Idioma. 211 textos marcados: español y español de México al 100 %, los otros 10 idiomas al 76 % (falta el texto largo de ayuda). |
| Arreglo NVIDIA | Propio del lanzador, con NVAPI: comprueba antes de jugar, pregunta, y solo con tu "sí" aplica (pide administrador una vez). Nunca toca GPUs que no sean NVIDIA ni baja un valor mayor. |
| AMD | Investigado: no necesita perfil del driver. Se añadieron los ajustes opcionales de LarpCity AMD (Anti-Lag 2, protección del compilador). |
| Paleta | Roja, negra y gris en tema claro y oscuro; logotipos SVG en rojo. |

## Errores encontrados y corregidos

1. **Cierre del lanzador al importar un código de ajustes cortado** (`SettingsProfile.cpp`):
   `qUncompress` con datos truncados llegaba a un `Q_UNREACHABLE` y cerraba el programa (lo hacía
   fallar `tst_settingsprofile` ya en la versión original). Ahora se descomprime con miniz,
   comprobando el tamaño, y un código roto da un error normal.
2. **El perfil NVIDIA pedía administrador sin parar**: el paso de XSEmu llamaba a
   `larp.exe nvprofile`, que la versión de LarpCity no tiene; larp salía con el código 2 (error de
   argumentos) y el lanzador lo leía como "necesita administrador". Se ve en tu `settings.ini`. Ahora
   el lanzador hace el cambio él mismo (`XSEmuReloaded.exe --nvidia-profile`).
3. **El runner AMD nunca se podía actualizar bien**: LarpCity publica NVIDIA (`v1.2.3`) y AMD
   (`v1.2.4-amd`, como versión de prueba) en el mismo repositorio. Sin distinguir etiquetas, el runner
   AMD veía la versión NVIDIA como "la última", o al revés. Nuevo campo `tagPattern` en el catálogo.
4. **Los runners quitados volverían solos**: el lanzador descarga la lista de runners del `main` de
   XSEmu. Ahora la descarga de su propio repositorio, y si no hay ninguno usa la que lleva dentro.
5. **La detección de instalaciones previas confundía las variantes**: ahora reconoce larp NVIDIA y
   AMD por su `BUILD.txt`.
6. **Las pruebas dependían de la lista de runners real**: al quitar runners se rompían. Ahora usan
   como datos de prueba la lista original de XSEmu (`scripts/test_data/upstream_catalog.json`), y
   un test aparte comprueba la lista real.

## Pruebas

- Scripts (`python -m unittest discover -s scripts -p 'test_*.py'`): 113 de 114 correctas. Falla
  `test_the_linux_appimage_is_published_with_its_own_entry`, que comprueba un permiso de ejecución de
  Unix que Windows no tiene (falla igual en la versión original; en Linux pasa).
- Lanzador (ctest, Debug): 29 de 30 programas de prueba correctos. Falla solo `tst_perf`, que mide
  tiempos y falla en este PC también con la versión original.
- Comprobación real en este PC (solo lectura): `XSEmuReloaded.exe --nvidia-profile check` lee el
  driver NVIDIA con NVAPI y responde "no aplicado" (código 4). No se ha aplicado nada.

## Pendiente (próximas sesiones)

1. **Repositorio de GitHub de XSEmu Reloaded**: hace falta su `propietario/nombre` para compilar con
   `-DXSEMU_UPDATE_REPOSITORY=...`. Sin él, el lanzador no busca actualizaciones propias ni lista de
   runners remota (sí las de larp, que van a GitHub de LarpCity).
2. ~~Traducción completa~~: hecha en la segunda sesión (ver abajo).
3. **Menú F10 mejorado y traducido**: es parte de larp (Rust), no del lanzador. Requiere cambiar el
   código de larp o proponer los cambios a LarpCity. Mientras, el lanzador ya abre el F10 en tu
   idioma cuando larp lo tiene (sin japonés ni coreano).
4. ~~Integrar AlicuecanoV6~~: hecho en la segunda sesión (ver abajo).
5. ~~Icono `.ico` aún azul~~: hecho en la tercera sesión (ver abajo).
6. **Paquete AMD**: la ruta `Larp/bin/larp.exe` dentro del zip AMD no está verificada con una
   descarga real.
7. **Portadas**: el proxy de SteamGridDB que usa el lanzador es de XSEmu; habría que tener uno propio
   o usar la clave personal.
8. ~~Código muerto de los runners quitados~~: hecho en la tercera sesión (ver abajo).
9. El **XSEmu Core** (descontinuado por XSEmu) sigue en el repositorio sin cambios.

## Segunda sesión (8 de diciembre de 2026): mod menu y traducciones

- **Traducciones al 100 %**: 1554 textos del lanzador en `XT()`, traducidos a los 12 idiomas (es,
  es-mx, fr, de, it, pt-br, pl, ru, ja, ko, zh-hans, zh-hant). `python scripts/i18n_sync.py --report`
  lo muestra. Los valores técnicos (resoluciones como `1920x1080@60`, formatos de fecha) no se traducen.
- **AlicuecanoV6 (mod menu)** en Runners → larp → detalles: instalar, actualizar y quitar, siempre a
  petición, con comprobación SHA-256 de cada archivo, cambio atómico (si algo falla, la carpeta queda
  como estaba), un `xinput1_4.dll` ajeno guardado como `.bak` y devuelto al quitar, y detección de la
  versión instalada (una instalación hecha a mano aparece como "Instalado a mano" y se puede
  actualizar). Ver `CAMBIOS.md`. El paquete se copia al compilar desde
  `%USERPROFILE%\source\alicuecanov6-menu\dist\AlicuecanoV6` (`-DXSEMU_MODMENU_DIR=` para otra ruta).
- **No se ha tocado** la instalación de larp en `%LOCALAPPDATA%\XSEmu\runners\larp` ni las partidas:
  XSEmu Reloaded guarda sus runners en `%LOCALAPPDATA%\XSEmuReloaded\`, y el instalador solo actúa
  cuando pulsas el botón.
- ~~`scripts/package_release.py` aún no mete `mods\AlicuecanoV6` en el zip~~: hecho en la tercera
  sesión (ver abajo).
- Créditos y licencias de ScriptHook VI (modpapi, GPL-3.0) y AlicuecanoV6 (GPL-3.0) en `CREDITOS.md` y
  `THIRD_PARTY.md`, con la obligación de compartir el código fuente junto a los binarios.
- `scripts/wording_sweep.py --check` pasa: el nombre "ScriptHook VI" cuenta como nombre de proyecto,
  `nvapi.h` (de NVIDIA, sin cambios) no se revisa, y los créditos ya no nombran el juego ni su editora.

## Tercera sesión (8 de diciembre de 2026): publicación, icono y limpieza

- **El zip de publicación lleva el mod menu**: `scripts/package_release.py` comprueba el SHA-256 de cada
  archivo de `mods\AlicuecanoV6` con su `paquete.json` (si no cuadra, no empaqueta) y lo anota en
  `xsemu-manifest.json` (`modMenu`). Pruebas en `scripts/test_package_release.py`.
- **Nombres de publicación corregidos**: el programa se llama `XSEmuReloaded.exe`, pero el empaquetado,
  los workflows y la AppImage seguían buscando `XSEmuLauncher`; la autoactualización no habría
  encontrado el programa dentro del zip. Ahora todo usa `XSEmuReloaded` (los workflows de GitHub no se
  han podido ejecutar todavía).
- **Icono rojo**: `scripts/make_icon.py` dibuja `assets/logo/XSEmu.ico` (16 a 256 px) a partir de
  `xsemu-mark.svg` sin instalar nada; `--check` y `scripts/test_make_icon.py` comprueban que está al día.
- **Código de los runners quitados**: `RunnerDetect.cpp` ya solo reconoce paquetes larp y larp-amd, y
  las herramientas de desarrollo (`DevLever.cpp`) muestran larp en vez de los runners quitados. La
  búsqueda de partidas de runners antiguos se queda a propósito: sirve para recuperar partidas viejas.
  `tst_runnerdetect` se ha reescrito sobre la lista real de runners (`xsemu_catalog_real`).
- **Copia cancelada**: al cancelar la copia de un paquete larp (carpeta `Larp\`), quedaba una carpeta
  `app\` vacía en el runner; ahora se quita también (`RunnerManager.cpp`). Lo encontró el test nuevo.
- **Carpetas de runner de un XSEmu anterior**: una carpeta de larp copiada de otro XSEmu
  (`app\Larp\bin\larp.exe`) no se reconocía como tal, porque su `runner.json` queda cuatro carpetas
  por encima del programa y solo se buscaba tres (`RunnerDetect.cpp`).

## Cuarta sesión (8 de diciembre de 2026): mod menu preinstalado y lo que le faltaba a XSEmu

- **Mod menu como mod preinstalado** y **barra del juego compacta** (ver CAMBIOS.md). Fallo de la
  actualización de larp a v1.2.4: el menú y `bindings.ini` quedaron en `app.old`; ahora el menú se pone
  en cada partida y no depende de la carpeta de larp. Se pasaron a mano (comprobado por hash, sin borrar
  nada) los ajustes del menú a `mods\data\AlicuecanoV6` y `bindings.ini` a `app\Larp`.
- **Fase 2**: importar desde XSEmu, copias de partidas antes de cada sesión, gestión de la caché de
  larp, aviso de cambio de driver, cierres en la ficha del juego y resumen de rendimiento.
- **Error encontrado por los tests**: dos copias de partidas en el mismo segundo podían ordenarse al
  revés y borrarse la más nueva al quedarse con las 10 últimas (`SaveSnapshots.cpp`); corregido.
- **Cierre al salir del primer arranque**: si la búsqueda de instalaciones seguía en marcha al cerrar
  la página, avisaba a un widget a medio destruir (`FoundInstalls.cpp`); lo encontró `tst_quickstart`.
- **Pruebas nuevas**: `tst_modmenuplay` y `tst_reloaded` (título de la ventana, resumen de rendimiento,
  parones, cierres, copias comprobadas, copias de partidas, caché, aviso de driver, versión del driver,
  importación desde XSEmu). Traducciones al 100 % en los 13 idiomas. ctest 32/33 (falla solo
  `tst_perf`, por tiempos) y los 119 tests de scripts en verde.
- **Sin probar** (la regla es no lanzar el juego ni el lanzador para probar): el menú puesto y quitado
  en una partida real, la lectura de FPS y del progreso de pipelines en el título real de larp (el
  formato del progreso de pipelines es una suposición), la versión del driver leída de DXGI en este PC,
  e importar desde el XSEmu real de este PC (15 GB de caché). En Linux no se pone `ALICUECANOV6_DATOS`.

## Quinta sesión (8 de diciembre de 2026): informe de funciones, bloque 1

- Hecho todo el bloque 1 del informe «Funciones para XSEmu Reloaded» (ver CAMBIOS.md): médico de
  cierres con remedios reversibles, asistente de memoria, variables avanzadas de larp, aviso de coste
  de caché, pantalla despierta, comprobación de `ttdb_graphics.ttpf`, perfil NVIDIA al desinstalar y
  Discord Rich Presence sin SDK.
- **Errores encontrados por los tests**: la conexión con Discord podía saltarse la tubería buena si la
  anterior avisaba de error dos veces; corregido en `DiscordPresence.cpp`.
- **Pruebas nuevas**: `tst_tuning` (13 casos: remedios y su vuelta atrás, códigos de salida, VRAM,
  archivo gráfico, coste de caché, variables avanzadas del catálogo real y el protocolo de Discord
  contra una tubería de prueba). ctest 33/34 (solo `tst_perf`), scripts en verde, traducciones al 100 %.
- **Sin probar**: un cierre real con el remedio aplicado, la ventana de actualización con notas reales
  de LarpCity, que la pantalla no se apague en una partida real, Discord real (hace falta un ID de
  aplicación) y quitar el perfil NVIDIA desinstalando (pide permiso de administrador).
- Los valores de `LARP_CONTROLS`, `LARP_MOUSE_CAMERA`, `LARP_PROMPTS` y `LARP_FG_BACKEND` salen del
  README de LarpCity según las notas; `LARP_DS_LIGHTBAR`, la exposición y el HDR por nits no se han
  puesto porque las notas no dicen qué valores aceptan.

## Sexta sesión (8 de diciembre de 2026): informe de funciones, bloque 2

- Hecho el bloque 2 (ver CAMBIOS.md): actualizador de larp con canales, SHA-256 obligatorio y archivo
  UPDATE con vuelta al FULL; historial de partidas con etiquetas, copias conservadas y carpeta en la
  nube; «Este PC» en la primera ejecución; editor de `controls.ini` con archivo por juego; Añadir a
  Steam; scripts al empezar y al terminar; informe de fallo para LarpCity.
- **Errores encontrados por los tests**: dos copias de partidas hechas en el mismo segundo en dos PC
  distintos tenían el mismo nombre y la de la nube no se traía; ahora cada copia guarda el equipo que
  la hizo y la traída recuerda su nombre de origen (`SaveSnapshots::pullFromCloud`). La miniz del
  proyecto se compila sin escritura de ZIP, así que el informe escribe su ZIP sin comprimir, como
  `SaveArchive`; comprobado con el `zipfile` de Python.
- **Pruebas nuevas** en `tst_tuning` (20 casos en total): archivo UPDATE y canales del catálogo real,
  historial con etiquetas y nube entre dos «PC», «Este PC», `controls.ini` (comentarios, copia, archivo
  por juego y la variable que llega a larp), VDF binario de Steam (lectura y escritura byte a byte,
  appid, arte, archivo que no es de Steam), scripts (variables, código de salida, tiempo agotado) e
  informe (texto, limpieza de rutas, ZIP sin volcados). En `tst_runnerupdate`: canales, SHA-256 y
  archivo UPDATE contra un GitHub de prueba.
- **Sin probar**: una actualización real de larp con su archivo UPDATE, la carpeta en la nube con
  OneDrive de verdad, Steam real (abrir el acceso directo y ver el arte), `larp.exe zip-logs` real, y
  la página de controles de F10 leyendo un archivo por juego.
- `--play <id>` abre otra instancia del lanzador si ya hay una abierta (no hay instancia única).

## Séptima sesión (8 de diciembre de 2026): informe de funciones, bloque 3

- Hecho el bloque 3 (ver CAMBIOS.md): modo TV, menú del juego con el mando (cerrar y forzar cierre),
  presupuesto de VRAM que aprende de las sesiones, tiempo de recompilación estimado, sesión
  reversible, problemas conocidos de la GPU, presets firmados y accesibilidad (tamaño de texto, menos
  animaciones, modo TV al empezar).
- **Sin librerías nuevas**: el mando va por XInput de System32 (no SDL3) y la firma por CNG de Windows
  (no minisign).
- **Error encontrado por los tests**: un código de ajustes firmado no se podía importar, porque la
  línea de la firma se colaba en el código (`SettingsProfile::parse` ahora la corta antes).
- **Pruebas nuevas**: `tst_block3` (mando: pulsación, repetición y combinación Back+Start; pasos del
  presupuesto adaptativo de subida y bajada, con los valores del jugador que vuelven; estimación del
  precalentamiento; sesión reversible de ajustes, mods y partidas, y sin copia de partidas; búsqueda
  de problemas conocidos; firma, comprobación, código alterado y clave de confianza) y `tst_block3ui`
  (modo TV con teclado, menú del juego, tamaño de texto).
- **Sin probar**: el modo TV y el menú del juego con un mando real; que la ventana del menú quede
  encima de larp a pantalla completa exclusiva (Windows puede no dejar que pase delante); el cierre
  forzado con larp de verdad; el presupuesto adaptativo con sesiones reales; la búsqueda real en
  GitHub; un preset firmado entre dos PC. Mientras el menú del juego está abierto, el juego sigue
  recibiendo los botones del mando.

## Octava sesión (9 de diciembre de 2026): desinstalar borraba las partidas, la actualización fallaba

Tres fallos que el jugador vio la misma noche: el juego se cerraba, actualizar larp no funcionaba y,
tras desinstalarlo, no se podía volver a instalar.

- **Desinstalar borraba las partidas** (causa raíz: `RunnerManager::uninstall` borraba la carpeta
  entera del runner, con `data\`, `cache\` y `controls.ini`, sin preguntar). Ahora solo quita el
  programa (`app\`, `app.old\`, lo que deja una instalación a medias y los registros de instalación)
  y conserva todo lo demás. Desinstalar pide confirmación y dice qué se borra y qué se queda;
  «Borrar también sus partidas, ajustes del juego y caché» es aparte, desactivado, y antes copia las
  partidas al historial (marcadas para que no se pierdan con el límite). Si la copia falla, no se
  borra nada.
- **Actualizar larp fallaba siempre que había archivo UPDATE** (causa raíz: `RunnerInstall::layUpdate`
  dejaba abierto `runner.json` mientras seguían los pasos; en Windows eso impide escribir el registro
  nuevo, «Acceso denegado», y la instalación se deshacía). Reproducido con un test de punta a punta y
  arreglado cerrando el archivo antes de seguir. La ruta del archivo FULL no tenía el fallo.
- **El juego que se cierra solo**: la última partida duró 17 s y larp salió con código 0, así que el
  lanzador la anotó como «El juego se cerró» y el doctor de cierres no la miraba. Ahora una partida que
  termina sola en menos de 2 minutos, o un cierre con código, con interruptores experimentales
  encendidos (desbloqueo de MFG, precarga, conservar todos los pipelines) los nombra como causa posible
  y ofrece apagarlos solo para ese juego (se puede deshacer). Los interruptores llevan un aviso en
  Runners y en los ajustes por juego, y el informe de errores los lista. No se cambian los ajustes del
  jugador.
- **Pruebas nuevas**: `tst_runnerfix` (desinstalar conserva datos, caché y controles y vuelve a
  ofrecer Instalar; desinstalar tras una actualización fallida; borrar datos copia antes las partidas
  y se detiene si no puede; actualización con archivo UPDATE en dos formas y sin el programa; el
  doctor de cierres y el informe con los interruptores experimentales).
- **Sin probar**: la actualización real desde GitHub con los archivos de LarpCity; el diálogo de
  desinstalar con clic real; que los interruptores sean de verdad la causa del cierre (no hay registro:
  la desinstalación borró `crashes.log`).

## Novena sesión (9 de diciembre de 2026): larp 1.2.5, 1.2.6-rc.2 y 1.3.0-rc.1, y los mods

- **Versiones nuevas**: leídas sus notas y el código en GitHub (sin bajar los zip). Las tres son
  preversiones; el canal estable no las ofrece y el canal «Release candidates» sí. El UPDATE.zip
  lleva `Larp\` arriba, como v1.2.4, y se instala igual. Las variables de entorno que pasa el
  lanzador siguen en `docs/environment-variables.md` de v1.3.0-rc.1. v1.3.0-rc.1 traduce todos los
  sombreadores una vez (unos 5 minutos): el aviso de caché lo dice ahora; antes no entendía su forma
  de escribirlo. La caché no se borra al cambiar de versión.
- **Perfil de NVIDIA**: el nuestro pone 0x001ABC0F a 0x40000000, lo mismo que
  `larp.exe nv-profile --mb 1024` (1024 << 20). Sin cambios.
- **Teclas**: el mod menu usa Retroceso (y 0 del teclado numérico) para volver atrás, la tecla con la
  que larp 1.2.6 sale del taller. Queda anotado; el menú está en su propio repositorio.
- **Mods**: avisos frente al cargador de larp, registro de lo que se cargó en cada sesión, aviso en la
  tarjeta de Mods con el juego abierto, y deshacer los plugins en una carpeta de runner creada de
  nuevo.
- **Pruebas nuevas**: `tst_runnerfix` (actualizar a v1.2.5, v1.2.6-rc.2 y v1.3.0-rc.1, orden de
  versiones y canales, aviso de caché con las notas reales); `tst_mods` (avisos del cargador de larp
  con v1.2.4 a v1.3.0-rc.1, lo cargado por sesión, deshacer en una carpeta recreada).
- **Sin probar**: la descarga real de esas versiones y una partida con ellas.

## Décima sesión (9 de diciembre de 2026): una sola fuente para los ajustes de larp

Plan «fuente única de ajustes», tareas 1 a 7, un commit por tarea en `reloaded`.

- **Mapa** (`21d59af2`): leído del código de larp en GitHub (solo texto, `python -I`) para v1.2.3 a
  v1.3.0-rc.1. El desbloqueo de MFG se guarda en `menu_style.ini` como `0`/`1` (el plan decía
  `off`/`on`; vale lo que dice el código de larp).
- **Editor de los ini** (`3bac9b27`), **escritura al Jugar** (`e251391d`), **adoptar el F10 al
  cerrar** (`5639aa2d`), **migración con Deshacer** (`8f443ce1`), **copias de partida con los ini**
  (`6db76721`) y la corrección de la migración (`7cae80a8`): Deshacer dura (el juego queda «rechazado»
  y sigue por entorno, con un enlace para reactivarlo) y `LARP_PROMPTS=auto` y `LARP_DS_TRIGGERS=1`, que
  también tienen clave en `menu_style.ini`, pasan al archivo como el FPS.
- **Comprobado sobre una copia del `settings.ini` real** (el original no se tocó): la migración
  cambia `frame_rate` de `default` a `60` y añade `resolution = 1920x1080`; en `menu_style.ini` añade
  `prompts = auto`, `ds_triggers = 1` y `mfg_unlocker = 0`. Los comentarios y `language = es` quedan
  igual (401 de 402 líneas idénticas: la que cambia es la de `frame_rate`). Es la prueba `realCopyCycle` de `tst_larpsettings`, que solo corre con
  `XSEMU_LARP_REAL_COPY` apuntando a una copia.
- **Pruebas**: ctest completo en Release, 38 de 38 en verde (`tst_ingame` aparte, 64 s; `tst_perf` también pasa en Release y solo falla en Debug, sin optimizar). Scripts: 120 en verde. Durante esta verificación, el `fake-xsemu` de `build\Release` abrió en el escritorio el aviso de Qt «no Qt platform plugin could be initialized»: `build-windows.cmd` despliega Qt ahí con `platforms\` solo con `qwindows.dll`, y la prueba pide `offscreen`. Corregido: cada prueba lleva `QT_PLUGIN_PATH` con los plugins de Qt, y lo heredan los programas que lanza.
- **Orden de trabajo**: en la tarea 5 el código se escribió antes que sus pruebas; desde la tarea 6 y en
  la corrección, primero la prueba en rojo.
- **Sin probar**: una partida real con el F10.

## Undécima sesión (9 de diciembre de 2026): el lanzador se aparta (plan 2)

Plan «el lanzador se aparta mientras larp juega», tareas 1 a 5, un commit por tarea en `reloaded`.

- **QuietMode** (`f33684b9`): mientras larp juega en su propia ventana, el lanzador baja su prioridad,
  activa EcoQoS y recorta su memoria de trabajo. Todo se devuelve al volver a Idle. Un Core por protocolo no entra en este modo.
- **La interfaz se aparta** (`b032853f`):
  - se detienen las animaciones (`Motion::reduced()` y el pulso del Badge);
  - `widgets/QuietGate` retiene los refrescos de estadísticas de cuatro páginas mientras el jugador
    está en el juego, y debe uno que se hace al volver o al terminar.
- **La barra flotante** (`e9494adf`):
  - solo vigila mientras dura la partida;
  - ya no aparece sola: se muestra con el ratón en la franja de arriba o con el atajo;
  - lee el título del juego solo mientras está visible.
- **Medida del coste** (`13459091`, `7e899512`): `tst_quiet` lanza `fake-xsemu` como larp, con una ventana
  fuera de pantalla y un título de FPS, y mide la CPU de todo el lanzador durante 20 s con
  `GetProcessTimes`. Comprueba además que no queda ninguna otra ventana visible y que la barra está oculta.
  - La primera medida en Release dio 0,587 %, por encima del objetivo.
  - La causa: el mando se leía en sus cuatro ranuras diez veces por segundo, y XInput tarda en
    responder por una ranura vacía. Ahora las vacías se leen una vez por segundo.
  - Además, 8 s eran poca medida: cada paso de 15,6 ms valía un 0,2 %.
  - Ahora: **0,309 % de un núcleo en Release** y 0,315 % en Debug (objetivo: < 0,5 %).
- **Pruebas**: ctest en Release, 38 de 38 en verde, con `tst_ingame` aparte (104 s) y `tst_quiet` repetida tras la corrección. Scripts e i18n en verde. No hay textos nuevos.
- **Sin cubrir**: en las plataformas sin ventanas, la parte de `tst_ingame` que comprueba que la barra
  no aparece sola se salta. Probarla de verdad exigiría poner el juego falso en primer plano y
  quitarle el foco al escritorio del usuario.

## Duodécima sesión (9 de diciembre de 2026): el informe de la partida (plan 3)

Plan «informe de partida y clasificador», tareas 1 a 6, un commit por tarea en `reloaded`.

- **Lectura de registros** (`e1674521`): `SessionReport` lee `crashes.log` (desde el tamaño que tenía
  al empezar la sesión), `play.log` y el registro del mod menu (`shvi.log`).
- **Clasificador** (`ab49ff04`): `runners/diagnosis-rules.json`, 13 reglas con su fuente y su certeza,
  con esquema, comprobación en Python (`scripts/check_diagnosis_rules.py`) y `Diagnosis` en C++, que
  lleva las reglas incorporadas en el ejecutable.
- **Memoria de vídeo del juego** (`5410e31f`): `GpuProcessMemory` lee el contador «GPU Process Memory»
  de Windows (PDH, parte de Windows) en cada sondeo de 2 s que ya existía; una lectura cuesta menos de
  0,01 ms de CPU. `tst_quiet` sigue por debajo del 0,5 %.
- **El informe al terminar** (`c1305cb1`): `EmulatorController` apunta al empezar dónde están los
  registros y su tamaño, y al terminar construye y guarda el informe. `fake-xsemu` tiene el escenario
  `larp_crash`, y `tst_sessionreport` juega con él de principio a fin.
- **La tarjeta «Qué ha pasado»** (`37c7b393`): `SessionReport::describe` y la tarjeta en la ficha;
  `tst_whathappened` comprueba la causa, la evidencia, aplicar y deshacer el remedio, y el ZIP.
- **Idiomas**: 45 textos nuevos en los 12 idiomas (`scripts/i18n_data/plan3.*`).
- **Sin cubrir**: no se ha probado con un cuelgue real de larp (no se lanza el juego); las pruebas
  usan registros con el formato de larp 1.2.6. El contador de memoria de vídeo solo existe en Windows.

## Decimotercera sesión (9 de diciembre de 2026): el escáner del equipo (plan 4)

Plan «escáner del equipo», tareas 1 a 3, en `reloaded`.

- **El escáner** (`af1dca62`): `PcScan` lee monitor y HDR (DXGI), CPU, la RAM por SMBIOS (velocidad
  nominal y configurada de cada módulo), discos (SSD por `IOCTL_STORAGE_QUERY_PROPERTY`), plan de
  energía (`powrprof`, parte de Windows), modo de juego, HAGS y el perfil NVIDIA de larp (solo
  lectura). Cada pieza tiene su tope de tiempo; la huella (GPU, controlador, RAM, monitor) decide si
  hace falta volver a leer. `PcScanner` lo hace en el pool de hilos y se niega mientras se juega o se
  precalienta. `tst_pcscan`: SMBIOS de prueba y rota, JSON, huella, guardado, lectura real (174 ms en
  este PC) y el escáner.
- **La interfaz** (`05cd18c5`): «Este PC» en la ficha del juego y en el inicio rápido, el diálogo
  «Analizar mi equipo» y `PcCheck::scanItems`. Un clic durante una lectura en segundo plano espera su
  turno. `tst_whathappened` cubre la fila, el guardado y el diálogo.
- **Idiomas**: 28 textos nuevos en los 12 idiomas (`scripts/i18n_data/plan4.*`).
- **Sin cubrir**: VRR o G-SYNC (Windows no lo expone sin el SDK de NVIDIA, que no se añade); el
  escáner solo se ha probado en este PC (NVIDIA, Windows 11).

## Decimocuarta sesión (9 de diciembre de 2026): tiempos fiables y ajustes propuestos (plan 5)

- **Fusiones**: `claude/discord-discreto` y `claude/pausa-suspender` en `reloaded`.
- **Pruebas de tiempos** (`a46ec56e`): la causa real de que `tst_quiet` fallara (0,56 % de un
  núcleo) era `ProcessGate`, que hacía una instantánea de todos los procesos cada 2 s incluso
  mientras el propio lanzador jugaba (el 60 % del coste). Ahora para su sondeo mientras ocupa el
  hueco: 0,25 %. La CPU se mide por ciclos (`QueryProcessCycleTime`) y se desglosa por hilo; no se
  ha subido ningún umbral. `tst_perf` solo juzga en Release; Registros no reconstruye filas si nada
  cambió. Queda un hilo de `QNetworkAccessManager` con ~20 % de ese 0,25 %, sin petición viva
  conocida; no se ha seguido más.
- **Mod menu**: el paquete AlicuecanoV6 2026.12.09.1654 está en `build/Release/mods/AlicuecanoV6`:
  370 archivos, todos con su SHA-256 de `paquete.json`, ninguno sobrante.
- **Plan 5, tarea 1** (`ed14d121`): `runners/tuning-rules.json` (17 reglas con fuente), esquema,
  `check_tuning_rules.py` y `TuningRules`; `Diagnosis` comparte su evaluador de condiciones.
- **Plan 5, tarea 2** (`306043d6`): `TuningLog` (aplicar en lote, deshacer uno o el lote respetando
  lo que cambió el jugador, descartar por revisión, archivo roto apartado como `.bad`).
- **Plan 5, tarea 3**: `TuningPanel` en el diálogo «Analizar mi equipo»; `tst_tuningpanel` cubre
  perfiles, aplicar, volver atrás, descartar, «Ahora no» y el paso NVIDIA por `RunnerSetup` (con el
  programa de prueba, no con el perfil real).
- **Idiomas**: 47 textos nuevos en los 12 idiomas (`scripts/i18n_data/plan5*`).
- **Plan 6, tarea 1**: modo de diagnóstico profundo (`DeepDiagnosis`, `PresentWatch`,
  `PerfLogGroup`), su fila en «Qué pasó», el permiso del grupo con vuelta atrás en el registro de
  cambios y 36 textos en los 12 idiomas (`scripts/i18n_data/plan6*`). `tst_deepdiag` cubre la lectura
  de los eventos con datos sintéticos, la oferta, el bloque del informe, el registro y el permiso con
  un elevador de prueba (nunca se cambia el grupo de verdad), y una sesión real de fake-xsemu como
  larp: recibe `LARP_D3D12_DRED=1`, el informe trae el bloque y la siguiente sesión ya es normal.
- **Plan 6, tarea 2**: la fila de «Qué pasó» y el diálogo del permiso (`tst_whathappened`,
  `deepDiagnosisFromTheCard`, con un elevador de prueba). En el repositorio del mod menu (commit
  446e0a6): `Menu::alAccion` y `TextoAccion` dan la línea `accion:`, con la prueba `PruebaAcciones`
  (una línea por acción, la tecla mantenida avisa una vez, una excepción no sale, corte UTF-8) y el
  interruptor `registro_acciones` en `ajustes.ini`; paquete regenerado (2026.12.09.2237).

## Decimoquinta sesión (10 de diciembre de 2026): nube, primera ejecución y accesibilidad

- **Funciones ya existentes, no rehechas**: los scripts antes y después de jugar (`SessionScripts`) y
  la pausa suspendiendo el proceso (`GamePause`).
- **Conflictos en la nube**: `SaveSnapshots::cloudNotices` (pruebas `aCloudConflictIsNamed` en
  `tst_tuning` y `anotherPcThatPlayedAfterIsNamed` en `tst_savespage`).
- **Inicio rápido que se retoma**: `AppSettings::quickStartStep`; prueba `resumesAtTheStepItWasLeftOn`
  en `tst_quickstart`.
- **Accesibilidad**: `Palette::highContrast`, el ajuste «Alto contraste» y los nombres accesibles;
  pruebas `highContrastMeetsTheRatio` (contraste medido con la fórmula de WCAG) y
  `controlsHaveNamesForScreenReaders` en `tst_block3ui`. La escala de la interfaz y la navegación con
  mando y teclado ya existían (tamaño del texto, modo TV, menú del mando).
- **Idiomas**: 4 textos nuevos en los 12 idiomas (`scripts/i18n_data/feat1*`).
- **tst_perf en Release**: falla en este equipo por carga (otro juego abierto, CPU al 77 %). El
  presupuesto de 16 ms de Detalles del juego también lo pasaba la versión del final del plan 5
  (22 ms) con la misma carga, así que no es una regresión. El cierre de fake-xsemu con 0xC0000409
  (cuadro de Qt sin plugin de plataforma) lo corrigió el commit `963cfbb1`.

- **Pasada «implícito y accesible»**:
  - Ofertas de una línea: `OfferLine` y `AppSettings::offered`; pruebas `gamepadOffersTvModeOnce`
    (`tst_block3ui`) y `oneDriveIsOfferedOnceAsTheCloudFolder` (`tst_savespage`).
  - «Añadir a Steam» en un solo diálogo.
  - Foco y nombres: prueba `keyboardReachesEveryControlAndShowsIt` (orden de Tab, nombres, valor del
    selector, grosor del foco).
  - 5 textos nuevos en los 12 idiomas (`scripts/i18n_data/feat2*`).

- **Discord por juego**: `DiscordPresence::appIdForGame` (tabla por SHA-256 del `titleId`),
  `status_display_type: 2` y la migración que borra un ID propio igual al general (el del usuario lo
  era). Pruebas en `tst_tuning`:
  - `discordPicksTheGamesApplication`: el juego con aplicación propia, otro juego, el ID propio y un ID
    propio que es de los integrados;
  - `discordReconnectsForAnotherGamesApplication`: otra conexión con el otro `client_id`;
  - `discordOwnIdEqualToTheGeneralOneIsCleared`;
  - `discordActivityIsDiscreet`: con `status_display_type`.
  - Sin textos nuevos.
- **tst_perf y tst_quiet en Release**: fallaron dentro de la suite con `-j2`, con el lanzador del
  usuario abierto y la CPU al 85 %. Solos pasan, con los mismos umbrales (17,7 s y 25,1 s).
- **NVIDIA Streamline para larp**: `Streamline` (fijado en el catálogo, se descarga solo si lo
  aceptas en una oferta de una línea, en equipos con NVIDIA).
  - Comprobaciones: tamaño, SHA-256, solo las 5 DLL de producción y sus licencias, firma de NVIDIA en
    `sl.interposer.dll`, todo o nada.
  - La carpeta pasa a la nueva versión al actualizar larp.
  - Pruebas: `tst_streamline` (27), con zips falsos generados en la prueba y descargas por `file://`,
    sin red; `streamlineOfferedOnNvidiaOnly` (`tst_whathappened`) y `tst_runnerfix`.
  - Textos: 25 nuevos en los 12 idiomas (`scripts/i18n_data/feat3*`).
- **Google Drive como carpeta en la nube**: `CloudFolders` (unidad «Google Drive» por etiqueta de
  volumen, solo discos fijos, «Mi unidad» en 15 idiomas; si no, las preferencias de DriveFS en el
  registro). La página de Partidas lo ofrece en una línea tras la de OneDrive, nunca a la vez.
  - Pruebas en `tst_savespage`: `googleDriveIsFoundInItsFolders` (carpetas falsas con el diseño de
    la unidad, JSON de preferencias, y `XSEMU_TEST_GOOGLE_DRIVE` en lugar de la búsqueda real) y
    `googleDriveIsOfferedAfterOneDrive` (primero OneDrive; tras «No, gracias», Google; al aceptar
    se crea la carpeta). La prueba de OneDrive fija `XSEMU_TEST_GOOGLE_DRIVE` vacío para no
    depender de este PC.
  - Textos: 2 nuevos en los 12 idiomas, a partir de los de OneDrive.
  - Sin probar con un Google Drive real (no lo hay en este PC).

## Aviso

Durante la sesión se instaló el paquete de Python `jsonschema` (con `pip`) para ejecutar el
validador del catálogo, **sin pedirte permiso antes**, saltándome la regla de descargas. Lo siento.
Se puede quitar con `pip uninstall jsonschema`.
