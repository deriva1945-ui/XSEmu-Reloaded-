<div align="center">

<img src="docs/readme/banner.svg" alt="XSEmu Reloaded: lanzador para juegos de Xbox Series en Windows" width="100%">

[![Licencia: GPL-3.0-or-later](https://img.shields.io/badge/licencia-GPL--3.0--or--later-C81E2B)](LICENSE)
[![Versión 0.1.0](https://img.shields.io/badge/versi%C3%B3n-0.1.0-C81E2B)](CHANGELOG.md)
[![Plataforma: Windows 10/11 x64](https://img.shields.io/badge/plataforma-Windows%2010%2F11%20x64-1B1B1F)](#requisitos)
[![Qt 6.8](https://img.shields.io/badge/Qt-6.8-1B1B1F)](https://www.qt.io/)
[![Idiomas: 13](https://img.shields.io/badge/idiomas-13-1B1B1F)](#características)

**Español** · [English](#english)

</div>

**XSEmu Reloaded** es un lanzador para Windows que organiza y arranca juegos de Xbox Series con el
runner **larp** de [LarpCity](https://git.larpcity.xyz/larpcity/larp). Es una versión modificada de
[XSEmu](https://github.com/zortos293/XSEmu) de **zortos293** y sus colaboradores, centrada en que todo
funcione a la primera, que no se pierda nada (partidas, ajustes, caché) y que, si algo falla, sepas
por qué.

> [!NOTE]
> XSEmu Reloaded **no es un emulador ni incluye juegos**. Es el programa que hay alrededor: biblioteca,
> ajustes, copias de seguridad y diagnóstico. Quien ejecuta el juego es larp, un programa aparte de
> LarpCity que el lanzador descarga de su propio servidor (`git.larpcity.xyz`) cuando tú lo pides.

<div align="center">
<img src="docs/readme/como-funciona.svg" alt="Cómo funciona: tu juego, XSEmu Reloaded, el runner larp y tu PC" width="100%">
</div>

## Índice

- [Por qué usarlo](#por-qué-usarlo)
- [Características](#características)
- [Requisitos](#requisitos)
- [Instalar](#instalar)
- [Actualizar](#actualizar)
- [Mod menu incluido](#mod-menu-incluido)
- [Compilar desde el código](#compilar-desde-el-código)
- [Preguntas frecuentes](#preguntas-frecuentes)
- [Un proyecto de una sola persona](#un-proyecto-de-una-sola-persona)
- [Créditos y licencias](#créditos-y-licencias)
- [Aviso legal](#aviso-legal)
- [English](#english)

## Por qué usarlo

- **No pierdes nada.** Antes de cada partida se guarda una copia de tus partidas (las 10 últimas por
  juego), y cualquier ajuste que el lanzador cambia se puede deshacer, uno a uno o todos a la vez.
- **Sabes qué ha pasado.** Si el juego se cierra, el lanzador lee los registros de larp y te dice la
  causa probable y qué probar, en tu idioma.
- **No estorba.** Mientras juegas, el lanzador baja su prioridad y se queda por debajo del 0,5 % de
  CPU.
- **No envía nada.** La búsqueda automática de actualizaciones viene desactivada, los informes se
  quedan en tu PC y nada sale sin que lo pidas.
- **Convive con el XSEmu original.** Usa su propia carpeta de datos y puede importar lo que tenías en
  XSEmu sin tocar el original.

<div align="center">
<img src="docs/readme/al-pulsar-jugar.svg" alt="Qué pasa al pulsar Jugar: copia de partidas, comprobaciones, ajustes del runner, la partida y el informe" width="100%">
</div>

## Características

Lo que XSEmu Reloaded añade o cambia respecto a XSEmu (lista completa en
[docs/reloaded/CAMBIOS.md](docs/reloaded/CAMBIOS.md)):

<table>
<tr><td width="50%" valign="top">

**Juego y runner**

- Runner principal, bien cuidado: **larp de LarpCity** para NVIDIA, AMD Radeon e Intel Arc (esta última,
  solo tarjetas de la serie B), con versión fijada, SHA-256 comprobado, actualizar, volver atrás y desinstalar.
- Alternativa sobre todo para NVIDIA GeForce RTX (AMD Radeon, en modo experimental): **[VODKA](https://git.gtahub.st/github/git.vodka.build--skuza--vodka)**
  de skuza (un fork de larp), fijado a v0.9.1. GitHub cerró su repositorio en diciembre de 2026, así que
  se descarga del espejo de la comunidad, siempre con el SHA-256 comprobado. larp sigue siendo el recomendado.
- **Perfil del driver de NVIDIA** que larp necesita, aplicado con tu confirmación y quitado al
  desinstalar.
- **NVIDIA Streamline** opcional (generación de fotogramas), descargado del GitHub oficial de NVIDIA
  solo si lo aceptas.
- Ajustes de larp desde una sola fuente, editor de `controls.ini` y variables avanzadas.
- Precalentamiento de shaders con el tiempo que tarda en tu PC, caché con copia y restauración, y
  aviso si cambias de driver.
- Pausa opcional del juego y barra del juego.

</td><td width="50%" valign="top">

**Diagnóstico y rendimiento**

- **«Qué ha pasado en la última partida»**: causa probable del cierre y qué probar.
- **Médico de cierres** y **asistente de memoria** que aprende de cada sesión y propone ajustes que
  puedes deshacer.
- **Analizar mi equipo**: monitor, HDR, RAM, discos, plan de energía, Game Mode, HAGS y perfil NVIDIA.
- Diagnóstico profundo opcional de una sesión y problemas conocidos para tu GPU.
- Resumen de rendimiento de cada partida y registro de todo lo que se ha cambiado.
- Informe para LarpCity listo para copiar, sin tu nombre de usuario ni rutas personales.

</td></tr>
<tr><td valign="top">

**Partidas**

- Copia antes de cada sesión y restauración desde la página Partidas.
- Carpeta en la nube con **OneDrive** o **Google Drive para escritorio**, con aviso de conflictos.
- Historial de partidas e «Volver a antes de la última sesión».

</td><td valign="top">

**Comodidad**

- **13 idiomas**, tema claro y oscuro en rojo, alto contraste y lectores de pantalla.
- **Modo TV** y menú del juego con mando.
- **Añadir a Steam**, **Discord Rich Presence** opcional y scripts antes y después de jugar.
- Primera ejecución por pasos que se puede retomar, y actualizaciones del lanzador con notas.

</td></tr>
</table>

## Requisitos

- **Windows 10 u 11 de 64 bits.**
- **Gráfica NVIDIA** (larp NVIDIA) o **AMD Radeon** (larp AMD) o **Intel Arc** serie B (larp Intel Arc) con DirectX 12 y el driver
  al día. Cada versión de larp indica sus requisitos en su tarjeta de la página Runners.
- Conexión a internet solo para descargar larp y, si quieres, portadas y actualizaciones.
- Un juego de Xbox Series que tengas derecho a usar. **Este proyecto no incluye juegos, claves ni
  firmware, ni explica cómo conseguirlos.**

## Instalar

1. Descarga `XSEmuReloaded-windows.zip` de la última versión en **Releases** y descomprímelo en una
   carpeta tuya. No hay instalador.
2. Abre `XSEmuReloaded.exe`. Tus datos van a `%LOCALAPPDATA%\XSEmuReloaded\`; los del XSEmu original
   no se tocan (puedes importarlos desde Ajustes).
3. Sigue la primera ejecución: en **Runners** instala larp (te enseña sus condiciones antes) y añade la
   carpeta de tu juego en la **Biblioteca**.
4. Pulsa **Jugar**.

## Actualizar

- **Lanzador:** Ajustes → Actualizaciones → **Comprobar ahora**. Si hay versión nueva, te enseña las
  notas y pide confirmación. La comprobación automática viene desactivada; puedes activarla ahí mismo.
- **larp:** desde su tarjeta en **Runners**: actualizar, elegir otra versión o volver a la anterior.

## Mod menu incluido

El lanzador incluye **AlicuecanoV6**, un mod menu opcional para el **modo historia**, hecho sobre
[ScriptHook VI](https://github.com/modpapi/scripthook-vi). Viene **desactivado**: se activa por juego en
la página **Mods** y se actualiza aparte del lanzador. Úsalo solo en el modo historia. No está afiliado
con la editora del juego ni con su estudio. Su código fuente está en [`mods/fuentes/`](mods/fuentes).

## Compilar desde el código

Necesitas Windows 10/11 x64, Visual Studio 2022 (Build Tools con C++), CMake 3.21 o posterior, Ninja y
Qt 6.8 (msvc2022_64).

```bat
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cmake -S launcher -B build\Release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:\Qt\6.8.3\msvc2022_64
cmake --build build\Release
ctest --test-dir build\Release -j2
python -m unittest discover -s scripts -p "test_*.py"
```

- El mod menu se copia junto al lanzador desde [`mods/AlicuecanoV6`](mods/AlicuecanoV6); con
  `-DXSEMU_MODMENU_DIR=<otra carpeta>` puedes usar otro paquete.
- Los repositorios de los que se actualizan el lanzador y el menú están en un solo sitio:
  [`launcher/cmake/Repositorios.cmake`](launcher/cmake/Repositorios.cmake).
- Para publicar una versión: anota los cambios en [CHANGELOG.md](CHANGELOG.md), crea la etiqueta
  `vX.Y.Z` y súbela; [`release.yml`](.github/workflows/release.yml) compila, empaqueta y adjunta el
  código fuente del menú.
- [AGENTS.md](AGENTS.md) es el mapa del repositorio, y [launcher/README.md](launcher/README.md) la guía
  del lanzador.

## Preguntas frecuentes

<details>
<summary><b>¿Es un emulador?</b></summary>

No. Es un lanzador. El que ejecuta el juego es larp, de LarpCity, un programa aparte con su propia
licencia (GPL-3.0) que el lanzador descarga de su propio servidor (`git.larpcity.xyz`) y comprueba antes de usar.
</details>

<details>
<summary><b>¿Incluye algún juego, clave o archivo de consola?</b></summary>

No, y no explica cómo conseguirlos. Solo funciona con juegos que tengas derecho a usar.
</details>

<details>
<summary><b>¿Puedo tenerlo a la vez que el XSEmu original?</b></summary>

Sí. Usa otra carpeta de datos (`%LOCALAPPDATA%\XSEmuReloaded\`) y no toca la del original. Si
quieres, Ajustes → **Importar desde XSEmu** copia tus ajustes y partidas.
</details>

<details>
<summary><b>¿Por qué solo larp (y VODKA)?</b></summary>

Para hacer una cosa bien: un runner con versión fijada, comprobado y con todo el diagnóstico pensado
para él. VODKA, fork de larp pensado sobre todo para NVIDIA RTX (AMD Radeon, en modo experimental), se
ofrece como alternativa. Los demás runners siguen en el XSEmu original.
</details>

<details>
<summary><b>¿Funciona con AMD?</b></summary>

Sí, con la variante AMD de larp, que LarpCity publica ya como versión estable junto a la de NVIDIA y la
de Intel Arc. Los fallos que veas ayudan mucho: cuéntalos en un issue.
</details>

<details>
<summary><b>¿Envía datos a algún sitio?</b></summary>

No por sí solo. Las portadas se piden a SteamGridDB, las actualizaciones a GitHub y Discord solo si lo
activas. Los informes de diagnóstico se quedan en tu PC hasta que tú decidas compartirlos.
</details>

<details>
<summary><b>El juego se cierra o va mal, ¿qué hago?</b></summary>

Mira **Qué ha pasado en la última partida** en Detalles del juego, prueba lo que propone y, si sigue,
abre un issue con la plantilla de fallo. Si el fallo es de larp, el lanzador prepara un informe para
LarpCity.
</details>

## Un proyecto de una sola persona

XSEmu Reloaded lo hace **una sola persona**, en su tiempo libre y **a su ritmo**. No hay fechas
prometidas. Si al probarlo **necesitas algo, algo falla o echas algo en falta, dímelo**: abre un
[issue](../../issues/new/choose) con la plantilla que encaje. Cada informe ayuda, aunque tarde en
contestar.

Lee [CONTRIBUTING.md](CONTRIBUTING.md) antes de mandar un cambio, y [SECURITY.md](SECURITY.md) si
encuentras un problema de seguridad.

## Créditos y licencias

XSEmu Reloaded existe gracias al trabajo de otras personas. Detalle completo en
[CREDITOS.md](CREDITOS.md) y [THIRD_PARTY.md](THIRD_PARTY.md).

| Proyecto | Qué aporta | Licencia |
|---|---|---|
| [XSEmu](https://github.com/zortos293/XSEmu) de **zortos293** y colaboradores | La base: el lanzador completo, su diseño y su código | GPL-3.0-or-later |
| [larp de LarpCity](https://git.larpcity.xyz/larpcity/larp) | El runner que ejecuta los juegos (no se incluye; se descarga de su propio servidor) | GPL-3.0-or-later |
| [VODKA](https://git.gtahub.st/github/git.vodka.build--skuza--vodka) de **skuza** | Runner alternativo, sobre todo para NVIDIA RTX (AMD Radeon experimental), fork de larp (no se incluye; se descarga del espejo de la comunidad) | GPL-3.0-or-later |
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

- XSEmu Reloaded **no está afiliado** con XSEmu, LarpCity, Microsoft, NVIDIA, AMD, la editora del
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

**XSEmu Reloaded** is a Windows launcher that organises and starts Xbox Series games with
[LarpCity's](https://git.larpcity.xyz/larpcity/larp) **larp** runner. It is a modified version of
[XSEmu](https://github.com/zortos293/XSEmu) by **zortos293** and contributors (GPL-3.0-or-later).

- **Not an emulator, no games included.** larp is a separate program the launcher downloads from its
  own server (`git.larpcity.xyz`), with its SHA-256 checked. No game files, keys or firmware are included or explained.
- **What it adds:** save backups before each session, an undo for every change it makes, a "what
  happened" report after a crash, a memory assistant that learns from each session, "Analyze my PC",
  the NVIDIA driver profile larp needs (with your consent), optional NVIDIA Streamline, OneDrive and
  Google Drive save folders, TV mode with a gamepad, Add to Steam, optional Discord Rich Presence,
  13 languages, high contrast and screen reader support. Full list (Spanish):
  [docs/reloaded/CAMBIOS.md](docs/reloaded/CAMBIOS.md).
- **Requirements:** Windows 10/11 x64, an NVIDIA or AMD Radeon GPU with DirectX 12.
- **Install:** download `XSEmuReloaded-windows.zip` from **Releases**, unzip, run
  `XSEmuReloaded.exe`, install larp from **Runners** and add your game folder.
- **Mod menu:** it ships the optional **AlicuecanoV6** story-mode menu (built on
  [ScriptHook VI](https://github.com/modpapi/scripthook-vi)), off by default; turn it on per game in
  **Mods**. Story mode only. Its source is in [`mods/fuentes/`](mods/fuentes).
- **One person, at their own pace.** This is made by a single person, with no promised dates. If you
  need something or something breaks while testing, please
  [open an issue](../../issues/new/choose); English is fine.
- **Credits:** [CREDITOS.md](CREDITOS.md) and [THIRD_PARTY.md](THIRD_PARTY.md). Not affiliated with or
  endorsed by XSEmu, LarpCity, Microsoft, NVIDIA, AMD, or the game's publisher or studio.
