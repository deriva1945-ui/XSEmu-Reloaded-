# Cambios de XSEmu Reloaded respecto a XSEmu

XSEmu Reloaded es una versión modificada de [XSEmu](https://github.com/zortos293/XSEmu) (GPL-3.0-or-later).
Base: XSEmu v0.7.1, commit `56518da0`. Cambios desde el 7 de diciembre de 2026. Esta lista cumple el
aviso de modificaciones del §5a de la GPL-3.0; los créditos completos están en [CREDITOS.md](../../CREDITOS.md).

## Nombre y datos

- El programa se llama **XSEmu Reloaded** (`XSEmuReloaded.exe`). Sus datos van a
  `%LOCALAPPDATA%\XSEmuReloaded\`, separados de los de XSEmu, que no se tocan.
- El repositorio del que se buscan actualizaciones (del lanzador y de la lista de runners) se fija al
  compilar con `-DXSEMU_UPDATE_REPOSITORY=propietario/nombre`, o con la variable de entorno del mismo
  nombre. Sin él, el lanzador no consulta nada y usa la lista de runners que lleva dentro.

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
  `mods\AlicuecanoV6\`, copiado al compilar desde `XSEMU_MODMENU_DIR` (no se guarda en el repositorio).
- Runners → larp (NVIDIA o AMD) → detalles: fila "AlicuecanoV6 (mod menu)" con su estado (no
  instalado, instalado y versión, instalado a mano, versión nueva disponible) y los botones Instalar /
  Actualizar / Quitar. Nada se instala sin pulsarlos, y no se puede con el juego abierto.
- Comprueba el SHA-256 de cada archivo con `paquete.json`, copia a archivos temporales, los verifica y
  luego los cambia de sitio; si algo falla, deja la carpeta como estaba. Guarda el registro en
  `shvi\alicuecanov6\paquete.json` (versión instalada y lista de archivos).
- Un `xinput1_4.dll` que no sea el proxy de ScriptHook VI se guarda como `xinput1_4.dll.bak` (o
  `.bak1`… si ya existe) y vuelve a su sitio al quitar el menú. Quitar borra solo los archivos de la
  lista y las carpetas que queden vacías: ajustes del menú, registros, copias propias y partidas se
  quedan.
- Avisa si `shvi\plugins\trainer.asi` (el trainer de ejemplo) sigue ahí, porque también abre con F4,
  y recuerda que el menú tiene su propio selector de idioma (F4).
- Código: `launcher/src/core/ModMenu.{h,cpp}`; pruebas: `launcher/tests/tst_modmenu.cpp`.
- `scripts/wording_sweep.py`: el nombre "ScriptHook VI" cuenta como nombre de proyecto (los créditos
  y licencias tienen que darlo) y la cabecera vendorizada `nvapi.h` no se revisa (un campo suyo
  contiene esas letras por casualidad).

## Actualizaciones del lanzador

- "Actualizar" abre primero un diálogo con las notas de la versión y el enlace a su página; solo se
  instala con "Instalar la actualización".

## Aspecto

- Paleta roja, negra y gris (claro y oscuro); logotipo en rojo.
- Icono del programa (`assets/logo/XSEmu.ico`) en rojo, generado por `scripts/make_icon.py` a partir
  del logotipo.

## Publicación

- El programa y los archivos de publicación se llaman `XSEmuReloaded` (zip de Windows, AppImage,
  workflows), y la autoactualización busca `XSEmuReloaded.exe` dentro del zip.
- El zip lleva `mods\AlicuecanoV6`, comprobado contra su `paquete.json`, y el manifiesto lo anota
  (`modMenu`).

## Limpieza

- `RunnerDetect.cpp` y `DevLever.cpp` ya no tienen código de los runners quitados; la búsqueda de
  partidas de runners antiguos se mantiene para poder recuperarlas.

## Errores corregidos

Ver [INFORME.md](INFORME.md).
