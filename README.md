# XSEmu Reloaded

> **XSEmu Reloaded** es una versión modificada de XSEmu (GPL-3.0-or-later), basada en XSEmu v0.7.1
> (`56518da0`) con la v0.7.3 fusionada (`78213461`): solo el runner larp de LarpCity (NVIDIA y AMD), perfil
> NVIDIA automático con tu confirmación, 13 idiomas y paleta roja. Cambios:
> [docs/reloaded/CAMBIOS.md](docs/reloaded/CAMBIOS.md) y [CHANGELOG.md](CHANGELOG.md). Créditos:
> [CREDITOS.md](CREDITOS.md). No es un proyecto oficial de XSEmu ni de LarpCity. Tras esta sección en
> español sigue el README original de XSEmu.

## Instalar

1. Descarga `XSEmuReloaded-windows.zip` de la última versión en la página **Releases** de este
   repositorio y descomprímelo en una carpeta tuya (no hace falta instalador).
2. Abre `XSEmuReloaded.exe`. Tus ajustes y datos van a `%LOCALAPPDATA%\XSEmuReloaded\`; los del XSEmu
   original no se tocan.
3. En **Runners** instala larp (te pide aceptar sus condiciones) y añade la carpeta de tu juego en la
   Biblioteca.

### El mod menu AlicuecanoV6

El mod menu (F4 en el juego, con ScriptHook VI) **va aparte y viene desactivado**:

- Se instala y se actualiza en **Ajustes → Actualizaciones → Mod menu AlicuecanoV6 → Buscar
  actualización → Instalar**. Llega de las releases de su propio repositorio (ver
  `launcher/cmake/Repositorios.cmake`), se comprueba el SHA-256 del zip y el de cada archivo, y se guarda en
  `%LOCALAPPDATA%\XSEmuReloaded\Launcher\mods\paquetes\AlicuecanoV6`, así que actualizar el lanzador no
  lo pierde. **Volver a la versión anterior** recupera la que había antes. Con el juego abierto no se
  instala nada.
- Para usarlo, actívalo en la página **Mods** del juego. Cada Jugar lo pone junto a larp y al cerrar el
  juego se quita; desactivarlo no deja nada atrás.
- Una instalación anterior que ya lo usaba lo mantiene activado.

## Actualizar

Nada sale del PC sin que lo pidas: la búsqueda automática de actualizaciones viene **desactivada**.

- **Lanzador:** Ajustes → Actualizaciones → **Comprobar ahora**; si hay versión nueva, **Actualizar
  lanzador** enseña las notas y pide confirmación. Si activas *Buscar actualizaciones automáticamente*,
  se comprueba unos segundos después de arrancar (salvo con la red en modo sin conexión).
- **Mod menu:** por separado, en la misma página (ver arriba). No hace falta recompilar ni actualizar el
  lanzador para tener una versión nueva del menú.

## Compilar

Requisitos: Windows 10/11 x64, Visual Studio 2022 (Build Tools con C++), CMake 3.21 o posterior, Ninja y
Qt 6.8 (msvc2022_64).

```bat
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cmake -S launcher -B build\Release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:\Qt\6.8.3\msvc2022_64
cmake --build build\Release
ctest --test-dir build\Release -j2
```

- Para llevar el mod menu junto al lanzador en una compilación local, pasa
  `-DXSEMU_MODMENU_DIR=<carpeta del menú>\dist\AlicuecanoV6` (el paquete que genera
  `herramientas\empaquetar.ps1` en el repositorio del menú). Sin él, el lanzador se compila sin el menú y
  lo instala desde sus releases.
- Los repositorios de GitHub de los que se actualizan el lanzador y el menú se cambian en **un solo
  sitio**: `launcher/cmake/Repositorios.cmake` (sustituye `OWNER`). Mientras empiecen por `OWNER/`, el
  lanzador no pregunta a nadie. La release que crea el workflow usa siempre el repositorio en el que corre.

## Publicar una versión

1. Anota los cambios en [CHANGELOG.md](CHANGELOG.md) (y, si quieres, en `docs/releases/v<versión>.md`,
   que abre las notas de la release).
2. `git tag v1.0.0` y `git push origin v1.0.0`. El workflow `.github/workflows/release.yml` compila,
   empaqueta `XSEmuReloaded-windows.zip` y `xsemu-manifest.json` y crea la release. Una etiqueta con
   sufijo (`v1.1.0-pre.1`) publica una pre-release.
3. El mod menu se publica desde su propio repositorio, con su propia versión.

---


<div align="center">

# XSEmu

**A Windows launcher for Xbox Series X|S (GDK) games and the runners that play them.**

**[Download XSEmu Launcher](https://github.com/zortos293/XSEmu/releases)**

[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-blue)](LICENSE)
[![Launcher: Qt 6](https://img.shields.io/badge/launcher-Qt%206-41CD52?logo=qt)](launcher/README.md)
[![Platform: Windows x64](https://img.shields.io/badge/platform-Windows%20x64-0078D6)](#requirements)
[![Status: experimental](https://img.shields.io/badge/status-experimental-red)](#status)

</div>

> **XSEmu Core is discontinued.** Development stopped on 7 December 2026 for lack of funding; the project is run by a student and funded only by donations. The last build rendered the in-game scene for the first time. XSEmu Launcher remains in active development, with support for multiple cores, per-core mod support, save transfer between cores and detection of existing installs.

XSEmu Launcher is the desktop app. Add your game folders, browse your library, and pick which
runner plays each game. The launcher installs community runners on request, each pinned to a
release or commit and checked against its SHA-256, shows which ones offer a shader pre-cache, moves
saves between them, and updates itself. When a runner's GitHub or Codeberg home is down, blocked or
gone, the launcher fetches it from that project's copy on [the community mirror](https://gtahub.st) instead,
held to the same SHA-256 or commit.

![XSEmu Launcher Library page with the Jump back in banner and the game grid](assets/readme/launcher-library.png)

<details>
<summary>Runner picker design preview</summary>

![XSEmu Launcher runner picker design on a fictional game's details page](assets/readme/launcher-runner-picker.png)

</details>

**XSEmu Core** was being rebuilt from scratch as a general Xbox Series → Windows translation layer;
it is discontinued (see the notice above). No Core ships and every game runs with a runner. The earlier Cores (the XCL-based one
in `crates/` and the VIctory-NVIDIA import in `core/`) were removed on 2026-12-02; git history keeps
them (`987651c` is the last commit with both).

## Get started

1. Download and extract `XSEmuLauncher-windows.zip` from
   [Releases](https://github.com/zortos293/XSEmu/releases).
2. Open `XSEmuLauncher/bin/XSEmuLauncher.exe`.
3. Add a game folder. Quick Start recommends a runner for your GPU; install
   it, then launch the game from **Library**. **Runners** lists the others.

Coming from 0.3.0: a game that was set to XSEmu Core now runs with your default runner, or the first
runner you have installed; with none installed, Play asks you to pick one. Your settings stay as
they were, and the old Cores' saves show on **Saves**, ready to transfer to a runner.

## Status

XSEmu is experimental software. Runners are third-party programs with their own compatibility and
their own bugs; this repository makes no compatibility claims for any title.

Runners and the parts they bring (NVIDIA DLSS, AMD FidelityFX, Intel XeSS, Microsoft's Agility SDK
and others) come from their authors and vendors under their own licences and terms, not from XSEmu.
Before the launcher installs, updates or adopts a runner from its list, it lists those terms with a
link to each text (or says the licence is unknown, where nobody knows it), and you must accept them;
it asks again only when they change. A runner you add yourself comes under its own repository's terms. Each runner's card on
**Runners** lists them too.

## Requirements

XSEmu Launcher runs on Windows 10 or 11, x64. Each runner lists its own needs on its card (GPU
vendor, VRAM, the Direct3D 12 runtime on Windows 10). Runners that build from source need the
toolchains the Runners page names (Git, Rust, the Visual Studio C++ build tools); the launcher can
install them.

## Build and test

See the [launcher guide](launcher/README.md#build). In short, on Linux:

```sh
cmake -S launcher -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
(cd build && QT_QPA_PLATFORM=offscreen ctest --output-on-failure)
python3 -m unittest discover -s scripts -p 'test_*.py'
```

[AGENTS.md](AGENTS.md) maps the repository: what each folder is for and where its tests live.

## Repository layout

| Path | Contents |
|---|---|
| [`launcher/`](launcher/) | XSEmu Launcher, the Qt desktop app: library, runners, saves, settings, updates. |
| `core/` | The discontinued XSEmu Core's code, unmaintained. |
| [`docs/`](docs/) | The launcher protocol and the save formats. |
| [`scripts/`](scripts/) | Release packaging, runner pinning, the PR check. |
| [`tools/sgdb-proxy/`](tools/sgdb-proxy/) | The SteamGridDB proxy the launcher's cover art goes through. |
| `assets/` | Logo and README images. |

## Upstream and licence

XSEmu is licensed under [GPL-3.0-or-later](LICENSE). It started from
[XCL](https://github.com/xcl-dev/xcl) and later carried an import of VIctory-NVIDIA; both are gone from
the tree now, and [UPSTREAM.md](UPSTREAM.md) says where they live in the history. Third-party sources
and the runners the launcher fetches are listed with their licences in
[THIRD_PARTY.md](THIRD_PARTY.md), and each runner's terms, the ones the launcher asks you to accept,
are its `terms` in [runners/catalog.json](runners/catalog.json). Code ported from another project carries a provenance note in the
file.

## Legal

XSEmu is not affiliated with or endorsed by Microsoft or AMD. Xbox is a
trademark of Microsoft.

- This repository contains no game files, console firmware, SDK headers or
  binaries, keys, or dumps. Do not commit or share any of them.
- XSEmu does not decrypt packages and does not bypass DRM.
- Runners run title code natively on your PC and are not a security sandbox. Run only titles and
  runners you trust.
