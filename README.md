<div align="center">

<img src="docs/readme/banner.svg" alt="XSEmu Reloaded: lanzador para juegos de Xbox Series en Windows" width="100%">

[![Licencia: GPL-3.0-or-later](https://img.shields.io/badge/licencia-GPL--3.0--or--later-C81E2B)](LICENSE)
[![Versión 1.2.0](https://img.shields.io/badge/versi%C3%B3n-1.2.0-C81E2B)](CHANGELOG.md)
[![Plataforma: Windows 10/11 x64](https://img.shields.io/badge/plataforma-Windows%2010%2F11%20x64-1B1B1F)](#requisitos)
[![Qt 6.8](https://img.shields.io/badge/Qt-6.8-1B1B1F)](https://www.qt.io/)
[![Idiomas: 13](https://img.shields.io/badge/idiomas-13-1B1B1F)](#qué-tiene)

**Español** · [English](#english)

</div>

**XSEmu Reloaded** es un lanzador para Windows que organiza y arranca tus juegos de Xbox Series. Es una
versión modificada de [XSEmu](https://github.com/zortos293/XSEmu), de **zortos293** y colaboradores,
centrada en que todo funcione a la primera, en no perder nada (partidas, ajustes, caché) y en que, si algo
falla, sepas por qué.

**[Descargar XSEmu Reloaded](../../releases/latest)** · [Novedades de la 1.2.0](docs/releases/v1.2.0.md) · [Todos los cambios](CHANGELOG.md)

> [!NOTE]
> **No es un emulador ni incluye juegos.** El juego lo ejecuta un *runner*, un programa aparte de otros
> autores que el lanzador descarga cuando tú lo pides, comprobando su SHA-256.

![Biblioteca de XSEmu Reloaded en lista, con la ficha de un juego de muestra al lado](docs/readme/biblioteca.png)

<details>
<summary>Más imágenes: ajustes y cómo funciona</summary>

![Página de ajustes, con su buscador y sus secciones](docs/readme/ajustes.png)

<img src="docs/readme/como-funciona.svg" alt="Cómo funciona: tu juego, XSEmu Reloaded, el runner y tu PC" width="100%">

<img src="docs/readme/al-pulsar-jugar.svg" alt="Qué pasa al pulsar Jugar: copia de partidas, comprobaciones, ajustes del runner, la partida y el informe" width="100%">

</details>

## Empezar

1. Descarga `XSEmuReloaded-windows.zip` de [Releases](../../releases/latest) y descomprímelo en una carpeta
   tuya. No hay instalador.
2. Abre `XSEmuReloaded.exe` y sigue los pasos: te recomienda un runner para tu gráfica, te enseña sus
   condiciones y lo instala.
3. Añade la carpeta de tu juego y pulsa **Jugar**.

Tus datos van a `%LOCALAPPDATA%\XSEmuReloaded\`. Puede convivir con el XSEmu original: no toca su carpeta, y
Ajustes → **Importar desde XSEmu** copia lo que tuvieras allí. Para actualizar: Ajustes → Actualizaciones →
**Comprobar ahora**; tus partidas y ajustes se conservan.

## Runners

| Runner | Para | Versión | De dónde sale |
|---|---|---|---|
| **[larp](https://git.larpcity.xyz/larpcity/larp)** de LarpCity, el recomendado | NVIDIA, AMD Radeon e Intel Arc serie B, cada una con su variante | 1.3.1 | Servidor de LarpCity |
| [VODKA](https://git.gtahub.st/github/git.vodka.build--skuza--vodka) de skuza | NVIDIA GeForce RTX | 0.9.2 | Espejo de la comunidad |
| [VODKA · AMD](https://git.gtahub.st/VGLALALA/vodka-rdna) de VGLALALA | Radeon RX 6000 y posteriores | 1.4.2 | Espejo de la comunidad |
| [Vodka Continued](https://git.gtahub.st/ClemEsBot1/vodka-continued) de ClemEsBot1, que sigue VODKA desde la 0.9.2 | NVIDIA GeForce RTX | 1.0.2 | Espejo de la comunidad |

El autor de VODKA retiró sus descargas en diciembre de 2026. VODKA y VODKA · AMD se instalan desde copias que
podrían desaparecer; las que ya tengas instaladas seguirán funcionando. Vodka Continued es la opción que sigue
recibiendo versiones, y en Reloaded es nueva: aún está poco probada.

De cada runner puedes ver **todas sus versiones**, con notas, tamaño y fecha, instalar la que quieras y volver
atrás. También puedes añadir un runner tuyo.

## Qué tiene

- **Biblioteca** en lista, con la ficha del juego al lado (qué está listo y qué falta antes de jugar), o en
  rejilla con portadas.
- **Partidas a salvo**: copia antes de cada sesión (las 10 últimas por juego), restaurar, y **exportar o
  importar todas en un solo archivo** comprobado. Carpeta en OneDrive o Google Drive si la quieres.
- **«Qué ha pasado en la última partida»**: si el juego se cierra, la causa probable y qué probar. Además, un
  médico de cierres, un asistente de memoria y **Analizar mi equipo**.
- **Ajustes con buscador**, los del juego por categorías, y los de VODKA a la vez en el lanzador y en su menú
  F10. Todo lo que el lanzador cambia se puede deshacer.
- **Shaders** preparados antes de jugar, con copia de la caché y aviso si cambias de driver.
- **Perfil del driver de NVIDIA** que necesitan los runners, siempre con tu permiso, y generación de
  fotogramas opcional.
- **Comodidad**: 13 idiomas, tema claro y oscuro, alto contraste, lectores de pantalla, modo TV con mando,
  añadir a Steam y Discord opcional.
- **Nada sale de tu PC sin que lo pidas.** Los informes se quedan en él y la búsqueda automática de
  actualizaciones viene desactivada.

La lista completa de diferencias con XSEmu está en [docs/reloaded/CAMBIOS.md](docs/reloaded/CAMBIOS.md).

## Mod menu

El lanzador trae **AlicuecanoV6 1.5.0**, un mod menu opcional para el **modo historia**, hecho sobre
[ScriptHook VI](https://github.com/modpapi/scripthook-vi). Se maneja con teclado y ratón, está en 13 idiomas y
tiene buscador. Entre otras cosas, te transformas en otros personajes y animales conservando dinero, armas y
munición, eliges cuánto dinero tener y con quién empiezas al cargar.

Viene **desactivado**: se activa por juego en la página **Mods**. Úsalo solo en el modo historia. Está probado
con larp y VODKA; en larp Intel Arc, VODKA · AMD y Vodka Continued aún no. Su código fuente está en
[`mods/fuentes/`](mods/fuentes).

## Estado

XSEmu Reloaded es software experimental. Los runners son programas de terceros, con su compatibilidad y sus
fallos, y este proyecto no promete que un juego concreto funcione. Antes de instalar cada uno, el lanzador
enseña las condiciones de todo lo que trae y tienes que aceptarlas.

Lo hace **una sola persona**, en su tiempo libre y sin fechas prometidas. Si algo falla o echas algo en falta,
abre un [issue](../../issues/new/choose). Antes de mandar un cambio, lee [CONTRIBUTING.md](CONTRIBUTING.md); para
un problema de seguridad, [SECURITY.md](SECURITY.md).

## Requisitos

- **Windows 10 u 11 de 64 bits.**
- **Gráfica con DirectX 12** y el driver al día: NVIDIA, AMD Radeon o Intel Arc serie B. Cada runner dice lo que
  pide en su tarjeta.
- Un juego de Xbox Series que tengas derecho a usar. Este proyecto no incluye juegos, claves ni firmware, ni
  explica cómo conseguirlos.
- Internet, solo para descargar runners, portadas y actualizaciones.

## Compilar

Necesitas Visual Studio 2022 (Build Tools con C++), CMake 3.21 o posterior, Ninja y Qt 6.8 (msvc2022_64).

```bat
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cmake -S launcher -B build\Release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:\Qt\6.8.3\msvc2022_64
cmake --build build\Release
ctest --test-dir build\Release -j2
python -m unittest discover -s scripts -p "test_*.py"
```

| Carpeta | Qué hay |
|---|---|
| [`launcher/`](launcher/) | El lanzador, en Qt 6 y C++17, y sus pruebas ([guía](launcher/README.md)) |
| [`runners/`](runners/) | El catálogo de runners: versiones, huellas y condiciones |
| [`mods/`](mods/) | El mod menu y el código fuente que le corresponde |
| [`docs/`](docs/) | Cambios, partidas, mods y notas de cada versión |
| [`scripts/`](scripts/) | Empaquetado, traducciones y comprobaciones |

[AGENTS.md](AGENTS.md) es el mapa completo del repositorio.

## Créditos y licencias

XSEmu Reloaded existe gracias al trabajo de otras personas. Detalle completo en
[CREDITOS.md](CREDITOS.md) y [THIRD_PARTY.md](THIRD_PARTY.md).

| Proyecto | Qué aporta | Licencia |
|---|---|---|
| [XSEmu](https://github.com/zortos293/XSEmu) de **zortos293** y colaboradores | La base: el lanzador completo, su diseño y su código | GPL-3.0-or-later |
| [larp de LarpCity](https://git.larpcity.xyz/larpcity/larp) | El runner que ejecuta los juegos (no se incluye; se descarga de su propio servidor) | GPL-3.0-or-later |
| [VODKA](https://git.gtahub.st/github/git.vodka.build--skuza--vodka) de **skuza** | Runner alternativo para NVIDIA RTX, fork de larp (no se incluye; se descarga del espejo de la comunidad) | GPL-3.0-or-later |
| [VODKA · AMD](https://git.gtahub.st/VGLALALA/vodka-rdna) de **VGLALALA** | Runner alternativo para AMD Radeon, a partir de VODKA (no se incluye; se descarga del espejo de la comunidad) | GPL-3.0-or-later |
| [Vodka Continued](https://git.gtahub.st/ClemEsBot1/vodka-continued) de **ClemEsBot1** | Runner alternativo para NVIDIA RTX, continuación de VODKA (no se incluye; se descarga del espejo de la comunidad) | GPL-3.0-or-later |
| [VIctory](https://github.com/Marvisak/VIctory) de **Marvisak**, [Darner](https://github.com/tyr0nsur/Darner) y [XCL](https://github.com/xcl-dev/xcl) | Los proyectos de los que parten larp y XSEmu | Ver cada proyecto |
| [ScriptHook VI](https://github.com/modpapi/scripthook-vi) de **modpapi** y su NativeDB | El cargador del mod menu | GPL-3.0-or-later; NativeDB CC BY 4.0 |
| AlicuecanoV6 de **Alicuecano** | El mod menu opcional ([código](mods/fuentes)) | GPL-3.0-or-later |
| [scout](https://github.com/voidstar0/scout) de **voidstar0** y [ragetools/vi-data](https://github.com/ragetools/vi-data) | Herramientas y datos que usa el mod menu | MIT / ver proyecto |
| [NVIDIA Streamline](https://github.com/NVIDIA-RTX/Streamline) | Generación de fotogramas opcional (no se incluye) | MIT |
| [Qt 6](https://www.qt.io/) | La interfaz | LGPL-3.0 |
| [NVAPI](https://github.com/NVIDIA/nvapi) | Cabeceras para el perfil del driver de NVIDIA | MIT |
| [miniz](https://github.com/richgel999/miniz) | Lectura de ZIP de partidas | MIT |
| [Iconsax](https://github.com/rendinjast/iconsax-react) | Iconos | MIT |
| [SteamGridDB](https://www.steamgriddb.com/) | Portadas | Términos de su API |
| [Discord](https://discord.com/) | Rich Presence opcional | Términos de su API |

Las fuentes de datos de referencia del mod menu (<https://gta.wiki> y <https://vicecityhub.eu>) están
citadas en [CREDITOS.md](CREDITOS.md); sus imágenes no se distribuyen.

**Licencia.** XSEmu Reloaded es software libre bajo la [GNU GPL versión 3 o posterior](LICENSE). Es
una versión modificada de XSEmu: los cambios empiezan el 2026-12-07 y se describen en
[docs/reloaded/CAMBIOS.md](docs/reloaded/CAMBIOS.md) (GPL-3.0, sección 5a). El arte de este README y el
logotipo son originales del proyecto.

## Aviso legal

- XSEmu Reloaded **no está afiliado** con XSEmu, LarpCity, Microsoft, NVIDIA, AMD, Intel, la editora del
  juego ni su estudio, ni lo respaldan. Xbox es marca de Microsoft; el resto de marcas son de sus
  dueños.
- Este repositorio **no contiene** archivos de juegos, firmware, claves, SDK de consola ni volcados, y
  el lanzador no descifra paquetes ni salta protecciones. No subas ninguno de esos archivos en issues
  ni pull requests.
- Los runners ejecutan código del juego en tu PC y no son un entorno aislado: usa solo juegos y
  runners en los que confíes.
- El mod menu es solo para el modo historia.

---

## English

**XSEmu Reloaded** is a Windows launcher that organises and starts your Xbox Series games. It is a modified
version of [XSEmu](https://github.com/zortos293/XSEmu) by **zortos293** and contributors (GPL-3.0-or-later).
**It is not an emulator and includes no games, keys or firmware.** Games run with a *runner*, a separate program
by other authors that the launcher downloads when you ask, checked against its SHA-256.

- **Get started:** download `XSEmuReloaded-windows.zip` from [Releases](../../releases/latest), extract it, open
  `XSEmuReloaded.exe`, install the runner it recommends, add your game folder and press **Play**.
- **Runners:** larp 1.3.1 by LarpCity (NVIDIA, AMD Radeon and Intel Arc B-series) is the recommended one. VODKA
  0.9.2 (NVIDIA RTX), VODKA · AMD 1.4.2 (Radeon RX 6000 and newer) and Vodka Continued 1.0.2 (NVIDIA RTX, new
  here and little tested) are alternatives from the community mirror. VODKA's author withdrew its downloads in
  December 2026, so the first two may stop being available. Every version of each runner can be installed.
- **What it adds:** a list library that shows what is ready before you play, save backups before each session,
  all your saves in one file, a "what happened" report after a crash, a memory assistant, searchable settings,
  an undo for every change, shader preparation, TV mode, Steam and optional Discord support, and 13 languages.
  Nothing leaves your PC unless you ask.
- **Mod menu:** the optional **AlicuecanoV6 1.5.0**, story mode only and off by default; turn it on per game in
  **Mods**. Its source is in [`mods/fuentes/`](mods/fuentes).
- **Requirements:** Windows 10 or 11 x64 and an NVIDIA, AMD Radeon or Intel Arc (B-series) GPU with DirectX 12.
- **Status:** experimental, made by one person with no promised dates. Please
  [open an issue](../../issues/new/choose) if something breaks; English is fine.
- **Credits and licences:** [CREDITOS.md](CREDITOS.md) and [THIRD_PARTY.md](THIRD_PARTY.md). Not affiliated with
  or endorsed by XSEmu, LarpCity, Microsoft, NVIDIA, AMD, Intel, or the game's publisher or studio.
