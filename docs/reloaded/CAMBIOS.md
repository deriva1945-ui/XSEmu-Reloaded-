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
- Interruptor en cada runner para abrir el menú F10 de larp en el idioma del lanzador
  (`LARP_LANGUAGE`; larp aún no tiene japonés ni coreano).

## Actualizaciones del lanzador

- "Actualizar" abre primero un diálogo con las notas de la versión y el enlace a su página; solo se
  instala con "Instalar la actualización".

## Aspecto

- Paleta roja, negra y gris (claro y oscuro); logotipo en rojo.

## Errores corregidos

Ver [INFORME.md](INFORME.md).
