# XSEmu Reloaded: plan por fases

Base: XSEmu `56518da0` (2026-12-07), lanzador Qt 6 / C++17 en `launcher/`. El XSEmu Core (`core/`)
está abandonado por su autor y se deja tal cual.

## Fase 1: cimientos (esta sesión)

- [x] Licencias revisadas (XSEmu y larp, GPL-3.0-or-later) y explicadas.
- [x] Proyecto con `LICENSE` (GPL-3), aviso de modificación y [`CREDITOS.md`](../../CREDITOS.md).
- [x] Nombre propio y carpetas de datos propias (`%LOCALAPPDATA%\XSEmu Reloaded\`), para no tocar la
      instalación de XSEmu ni las partidas que ya tienes.
- [x] Runners: solo larp (LarpCity), variante NVIDIA y variante AMD. Fuera el resto.
- [x] Paleta roja, negra y gris en los modos claro y oscuro, logotipo incluido.
- [x] Sistema de idiomas con los 13 idiomas y selector en Ajustes.
- [x] Arreglo de NVIDIA con NVAPI DRS, con aviso y confirmación, y solo en GPUs NVIDIA.
- [x] Actualizaciones manuales: el lanzador y larp se comprueban en GitHub, se muestran las notas de
      la versión y no se instala nada sin que lo aceptes.
- [x] Revisión de fallos e informe en [`INFORME.md`](INFORME.md).

## Fase 2: traducción completa de la interfaz

- Pasar los textos que quedan en inglés por `XT()` (unos 1.700 distintos) y completar los 13 archivos `launcher/i18n/*.json` (`scripts/i18n_sync.py`).
- Revisión por hablantes nativos, sobre todo ja, ko, zh-hans, zh-hant, ru y pl.

## Fase 3: AlicuecanoV6 y ScriptHook VI

- Al instalar larp, ofrecer ScriptHook VI (lo descarga el usuario, con su licencia) y el menú
  AlicuecanoV6 (`.asi` + `idiomas/*.txt`), en `bin\shvi\` y `bin\shvi\plugins\`.
- Mostrar sus créditos en la página del runner y en Acerca de.
- Pasarle al menú el idioma del lanzador.

## Fase 4: menú F10 de larp

- El menú F10 es de larp, no del lanzador: traducirlo y mejorarlo es cambiar el código de LarpCity
  (Rust). Hay dos caminos: proponer los cambios a LarpCity (lo mejor para todos) o publicar un larp
  propio, GPL-3 y con su código, y que el lanzador lo ofrezca como variante.
- larp ya tiene `LARP_LANGUAGE` y 9 idiomas en el F10. Faltan pl, ru, ja, ko, zh-hant (y revisar el
  resto). El lanzador ya le pasará el idioma elegido.

## Fase 5: pulido y publicación

- Repositorio propio en GitHub, CI y la primera versión publicada con `xsemu-manifest.json`.
- Instalador, firma del ejecutable y pruebas en equipos AMD.
