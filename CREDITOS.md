# Créditos de XSEmu Reloaded

XSEmu Reloaded es una **versión modificada de [XSEmu](https://github.com/zortos293/XSEmu)**. Casi todo
su código es trabajo de otras personas, que se reconoce aquí. Las licencias de cada pieza están en
[`LICENSE`](LICENSE), en [`THIRD_PARTY.md`](THIRD_PARTY.md) y en cada carpeta de `launcher/third_party/`.

> **Aviso de modificación (GPL-3.0, sección 5a).** Este programa es una versión modificada de XSEmu
> (commit `56518da0` de `zortos293/XSEmu`, 2026-12-07, con la v0.7.3 de upstream fusionada después: commit
> `78213461`, 2026-12-10). Los cambios de XSEmu Reloaded empiezan el
> 2026-12-07 y se describen en [`docs/reloaded/CAMBIOS.md`](docs/reloaded/CAMBIOS.md). Como XSEmu, se
> distribuye bajo la **GNU GPL versión 3 o posterior**.

## XSEmu (la base)

- Proyecto: <https://github.com/zortos293/XSEmu>. Licencia: GPL-3.0-or-later.
- Autor principal: **Zortos (zortos293)**, con aportes de, entre otros, trustno1-coder, Marvis
  (Marvisak), 101Leafy, readmet3xt-lab, James, Manley.B, fxceless, Duff, JoeY54, ghptc, Maraco91,
  Vyacheslav Venglovsky y el resto de personas que aparecen en el historial de Git (`git shortlog -sn`).
- De ahí vienen el lanzador completo (biblioteca, runners, partidas, mods, ajustes, vista de juego,
  actualizaciones), su diseño visual y el XSEmu Core (que su autor dio por terminado el 2026-12-07 y
  se conserva sin cambios).
- XSEmu partió a su vez de [XCL](https://github.com/xcl-dev/xcl) (ivall y colaboradores de XCL) y de
  VIctory-NVIDIA (sus autores). Ver [`UPSTREAM.md`](UPSTREAM.md).
- XSEmu Reloaded **no está afiliado** con el proyecto XSEmu ni con sus autores, ni lo respaldan.

## larp (LarpCity), el runner principal

- Proyecto: <https://git.larpcity.xyz/larpcity/larp> (el servidor propio de LarpCity; ya no está en GitHub). Licencia: GPL-3.0-or-later.
- LarpCity es la versión comunitaria de larp, que a su vez es una modificación de
  [VIctory](https://github.com/Marvisak/VIctory) (Marvisak). Su README da las gracias a CNF (código de
  larp, commit `1c2a608`), VIctory, Darner y XCL. Variantes: Windows NVIDIA, Windows AMD y Windows Intel Arc
  (serie B), todas en la versión estable v1.3.1.
- **XSEmu Reloaded no incluye larp.** El lanzador descarga del servidor oficial de LarpCity la versión
  que tú elijas, comprueba su SHA-256 y la ejecuta como programa aparte. El paquete de LarpCity trae
  sus propias licencias y archivos de terceros: DLSS y Streamline de NVIDIA, FidelityFX de AMD,
  Agility SDK de Microsoft, SDL3 y el runtime de VC++.

## VODKA (skuza), runner alternativo, sobre todo para NVIDIA RTX

- Proyecto: copia en el espejo de la comunidad, <https://git.gtahub.st/github/git.vodka.build--skuza--vodka>
  (GitHub cerró su repositorio original, `skuza-oss/vodka`, en diciembre de 2026, y el 25-12-2026 su
  autor retiró el resto de sus descargas). Licencia:
  GPL-3.0-or-later. Autor: **skuza**.
- Fork de larp (de VIctory a través de la build de CNF) para Windows x64, hecho sobre todo para
  tarjetas NVIDIA GeForce RTX (AMD Radeon es experimental). Su README da las gracias a larp (Community), la build de GIMZZY, Darner y otros.
- **XSEmu Reloaded no incluye VODKA.** El lanzador descarga `vodka-win64.zip` de la release v0.9.2 del
  espejo de la comunidad, comprueba su SHA-256 y ejecuta `vodka.exe` como programa aparte (no su lanzador
  `vodka-launcher.exe`). Los componentes que el paquete deja a su propio lanzador (Agility SDK de
  Microsoft, SDL3, DLSS y Streamline de NVIDIA, acelerador DLSS INT8 de sdli1995, MFG Unlocker de
  dashdogy, FidelityFX de AMD y XeSS de Intel) se descargan de sus editores con los mismos SHA-256
  que fija ese lanzador, cada uno con su licencia al lado, y solo al instalar VODKA.

## VODKA · AMD (vodka-rdna), runner alternativo para AMD Radeon

- Proyecto: copia en el espejo de la comunidad, <https://git.gtahub.st/VGLALALA/vodka-rdna>. Licencia:
  GPL-3.0-or-later. Autor: **VGLALALA**, a partir de VODKA de **skuza**.
- **XSEmu Reloaded no lo incluye.** El lanzador descarga `vodka-rdna-win64.zip` de la release v1.4.2,
  comprueba su SHA-256 y ejecuta `vodka.exe` como programa aparte. El resto de componentes se descarga
  igual que con VODKA, cada uno con su licencia y solo al instalarlo.

## Vodka Continued, runner alternativo para NVIDIA RTX

- Proyecto: <https://git.gtahub.st/ClemEsBot1/vodka-continued>, su única casa. Licencia: GPL-3.0-or-later.
  Autor: **ClemEsBot1**, que sigue VODKA de **skuza** desde su última versión, la 0.9.2.
- **XSEmu Reloaded no lo incluye.** El lanzador descarga `vodka-continued-win64.zip` de la release
  `vodka-continued-1.0.2`, comprueba su SHA-256 y ejecuta `vodka-continued.exe` como programa aparte. El
  resto de componentes se descarga igual que con VODKA, cada uno con su licencia y solo al instalarlo.
- La entrada del catálogo parte de la que hizo XSEmu (cambio 142628a2 de **zortos293**).

## NVIDIA Streamline (descarga opcional para larp)

- Proyecto: <https://github.com/NVIDIA-RTX/Streamline>, versión v2.14.16. Licencia: MIT (NVIDIA
  Corporation).
- **XSEmu Reloaded no lo incluye.** Si lo aceptas en Detalles del juego (solo con gráfica NVIDIA y
  cuando larp lo necesita), el lanzador descarga el SDK oficial de NVIDIA y comprueba su SHA-256.
  Después copia junto a `larp.exe` (carpeta `streamline\`) solo las 5 DLL de producción, la licencia
  MIT de Streamline y las licencias de NVIDIA que van con esas DLL. Por último borra el zip.

## AlicuecanoV6 menu (mod opcional incluido)

- Menú de trucos de **Alicuecano** para el modo historia del juego que ejecuta larp, hecho sobre
  ScriptHook VI. Licencia: GPL-3.0-or-later. Viene **desactivado**: se activa por juego en la página
  Mods y se actualiza aparte del lanzador. Antes de copiar nada se comprueba el SHA-256 de cada
  archivo con su `paquete.json`; al quitarlo se borran solo sus archivos y se devuelve el
  `xinput1_4.dll` que hubiera antes. Las partidas no se tocan.
- Se distribuye en [`mods/AlicuecanoV6/`](mods/AlicuecanoV6) **sin imágenes de terceros**: el menú
  usa sus propios iconos de reserva. Úsalo solo en el modo historia; no está pensado para jugar en
  línea.
- **Código fuente (GPL-3.0, sección 6).** El del menú va en el propio repositorio
  ([`mods/fuentes/`](mods/fuentes)) y como archivo adjunto de cada release del lanzador. El de
  ScriptHook VI, con los cambios que usa el menú, va al lado (`scripthook-vi-reloaded-fuentes.zip`); el
  proyecto original está en <https://github.com/modpapi/scripthook-vi> (base: commit `ef2041e`).
- Construido sobre (detalle en el `CREDITOS.md` del propio menú, que se instala con él):
  - [ScriptHook VI](https://github.com/modpapi/scripthook-vi) de **modpapi** (GPL-3.0-or-later) y su
    NativeDB (CC BY 4.0).
  - [scout](https://github.com/voidstar0/scout) de **voidstar0** (MIT).
  - [ragetools/vi-data](https://github.com/ragetools/vi-data).
  - Nombres y datos de referencia consultados en <https://gta.wiki> y en <https://vicecityhub.eu>
    (base de datos: <https://vicecityhub.eu/database>; términos: <https://vicecityhub.eu/terms>). Sus
    imágenes **no** se incluyen en el paquete público.
- El menú no está afiliado con la editora del juego ni con su estudio, ni lo respaldan.

## Bibliotecas y recursos usados por el lanzador

| Pieza | Autor | Licencia | Uso |
|---|---|---|---|
| [Qt 6](https://www.qt.io/) | The Qt Company y colaboradores | LGPL-3.0 | Interfaz del lanzador, enlazado dinámicamente |
| [NVAPI](https://github.com/NVIDIA/nvapi) (cabeceras) | NVIDIA Corporation | MIT | Arreglo del perfil del driver de NVIDIA (`launcher/third_party/nvapi/`) |
| [miniz](https://github.com/richgel999/miniz) 3.1.2 | Rich Geldreich y colaboradores | MIT | Leer los ZIP de las partidas |
| [Iconsax](https://github.com/rendinjast/iconsax-react) | rendinjast | MIT | Iconos del lanzador |
| [SteamGridDB](https://www.steamgriddb.com/) | SteamGridDB | Términos de su API | Portadas, a través del proxy de XSEmu |
| [Discord](https://discord.com/) (Rich Presence) | Discord | Términos de su API | Estado «Jugando» opcional, por la conexión local de Discord (sin SDK incluido) |

## Marcas

Xbox es marca de Microsoft. NVIDIA, GeForce y DLSS son marcas de NVIDIA Corporation. AMD, Radeon y
FidelityFX son marcas de Advanced Micro Devices. El nombre del juego y el de su editora son marcas de
sus dueños. Ninguna de estas empresas está afiliada con XSEmu Reloaded ni lo
respalda. XSEmu Reloaded no contiene archivos del juego, firmware, claves ni SDK de consola: necesitas
tu propia copia del juego.
