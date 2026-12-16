# Bloque 2 · Lo nuevo de XSEmu v0.7.4–v0.7.8 — plan de implementación

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** traer de upstream (v0.7.4–v0.7.8) VODKA v0.7.5 completo, la instalación robusta, el desplazamiento táctil, los runners en una línea y la página de ajustes del juego con categorías y búsqueda, adaptado a Reloaded y en los 13 idiomas.

**Architecture:** se porta commit a commit, nunca con `git merge`. Ninguna de las dos bases es ancestro de la otra: la nuestra es a054270a, con el mismo árbol que upstream 78213461. Por eso los diffs fiables son:
- lo nuestro: `git diff a054270a HEAD -- <f>`;
- lo suyo: `git diff 78213461 v0.7.8 -- <f>`.

Los archivos que nunca tocamos entran con `git diff 78213461 v0.7.8 -- <f> | git apply -3`:
- `scripts/pin_runners.py`;
- `.github/workflows/pin-runners.yml`;
- `launcher/tests/tst_runners.cpp`;
- `launcher/tests/tst_controllers.cpp`.

El resto se porta a mano, hunk a hunk. Las pruebas de upstream corren contra el catálogo de prueba, que se actualiza a v0.7.8. Nuestro `runners/catalog.json` solo cambia en T3.

**Tech Stack:** Qt 6.8 / C++17 (MSVC, Ninja), QtTest, Python 3 (scripts del catálogo y de i18n).

**Spec:** `docs/superpowers/specs/2026-12-16-bloque2-zortos-design.md`. Notas con commits y líneas: `.superpowers/sdd/bloque2-zortos-notes.md`.

## Global Constraints

- Compilar y probar a baja prioridad: `cmd //c start //low //wait //b "" "C:\Users\deriv\AppData\Local\Temp\claude\s\014147828452\scratchpad\build\build-release.cmd"`; filtrar con `CTEST_ARGS="-R one_name"`.
- Comprobaciones Python:
  - `python -m unittest discover -s scripts -p "test_*.py"`;
  - `python scripts/i18n_sync.py --check`;
  - `python scripts/check_runner_catalog.py`;
  - `python scripts/wording_sweep.py --check`.
- Todo texto visible pasa por `XT()`. Se traduce a los 13 idiomas de `launcher/i18n` con las listas de `scripts/i18n_data`. Nunca ejecutar `textos.py`.
- Nunca escribir el título del juego ni su title id.
- Nunca abrir el juego, la GUI del lanzador ni un runner.
- No publicar, no crear tags, no hacer push.
- El mod menu nunca debe colgar el juego ni bloquear Jugar.
- Las partidas se copian, nunca se mueven.
- Mantener créditos y licencias de upstream.
- Commits en español, autor `DerivARK2019 <deriva1945-ui@users.noreply.github.com>`, terminando en `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- No son regresiones: `tst_quiet` y `tst_perf` a baja prioridad.
- Nunca `git merge` de upstream.
- Los pins y `supersededVersions` del `larp-amd` de upstream (iceboerg00) nunca llegan a nuestro catálogo.

## Review Focus

1. **Ningún texto inglés ni etiqueta rota en español.**
   - El origen de un valor por defecto se pasa como dato (`DefaultFrom` + `defaultText`). Nunca se reparsea «Default (…)».
   - Las listas «a, b y c» usan `QLocale::createSeparatedList`.
   - Test bajo traductor `es` en Task 6.
2. **Un cambio de `note` en un término no vuelve a pedir aceptación** (`termsKeyIgnoresTheNote`, Task 3).
3. **Nada del `larp-amd` de upstream llega a nuestro catálogo.** Nuestro `larp-amd` sigue siendo el de LarpCity y no tiene `supersededVersions` (test Python en Task 3).
4. **Instalación.**
   - Cancelar entre descargas no emite `finished` dos veces ni toca un objeto ya terminado.
   - Una copia a la que le falta un archivo descargado se ofrece reparar y sigue pudiendo jugar (Task 2).
5. **Una categoría ausente o desconocida nunca rechaza un runner.** Un runner personalizado sin `category` carga como «Otros» (Task 3).

---

### Task 1: Base — catálogo de prueba v0.7.8 y código de catálogo

**Files:**
- Modify: `scripts/test_data/upstream_catalog.json`. Se sustituye entero por `git show v0.7.8:runners/catalog.json`.
- Modify: `runners/catalog.schema.json`:
  - `category`, opcional por ahora, con enum `graphics|performance|display|controls|gameplay|console|other`, en options y settings;
  - `supersededVersions`: array único de strings no vacíos;
  - `fetchLists`: array, minItems 1, único, de rutas.
- Modify:
  - `launcher/src/core/Runner.h`: `SettingCategory`, `category` en Option ~l.238 y en Setting ~l.253, y `supersededVersions` junto a `brokenVersions` ~l.332;
  - `launcher/src/core/Runner.cpp`: `fromName`, `label`, y que `forLinux` vacíe `supersededVersions`;
  - `launcher/src/core/RunnerCatalog.cpp`: leer `category` junto a `advanced` ~l.526-560, `supersededVersions` con su validación, y aceptar `fetchLists` sin usarlo.
- Modify: `launcher/src/core/RunnerManager.cpp`, por `supersededVersions`:
  - `target()`;
  - la comprobación `upstreamNewer` ~l.800/803;
  - la negativa a reparar.
- Modify: `launcher/src/core/ProgressParsers.cpp` ~l.113. Las líneas de Darner son `translating shaders|making pipelines: D of N, S s` y `pipelines (?:known|listed)`. Se portan a mano junto a nuestras +29 líneas.
- Modify: `scripts/check_runner_catalog.py`:
  - `supersededVersions` nunca nombra el pin;
  - `fetchLists` solo nombra rutas de `fileSha256` de un runner con `fetches`.
- Apply (`git apply -3`): `scripts/pin_runners.py`, `.github/workflows/pin-runners.yml`, `launcher/tests/tst_runners.cpp`, `launcher/tests/tst_controllers.cpp`.
- Test:
  - `launcher/tests/tst_runnercatalog.cpp`, `tst_runnerupdate.cpp`, `tst_mods.cpp` y `tst_ingame.cpp`, con los hunks de c6b35262, f9dcbaef, 7199faa6 y aae31f61 que siguen al catálogo de prueba;
  - `scripts/test_check_runner_catalog.py`, `scripts/test_pin_runners.py`.

**Interfaces:**
- Produces (`Runner.h`):
  - `enum class SettingCategory { Graphics, Performance, Display, Controls, Gameplay, Console, Other };`
  - `namespace SettingCategories { SettingCategory fromName(const QString&); QString label(SettingCategory); }`. `fromName` cae en `Other` si el nombre falta o es desconocido. `label` devuelve `XT("Graphics")`… `XT("Other")`, nunca `QStringLiteral` en inglés.
- Produces: `SettingCategory RunnerSpec::Option::category` y `RunnerSpec::Setting::category`, los dos `= Other`.
- Produces: `QStringList RunnerSpec::supersededVersions` y `bool isSupersededVersion(const QString&) const`. Compara sin distinguir mayúsculas; una versión vacía da false.

- [ ] **Step 1: Catálogo de prueba y tests que fallan.**
  - Sustituir el catálogo de prueba.
  - Aplicar los cuatro archivos sin tocar.
  - Portar a `tst_runnercatalog`:
    - `categoriesAreReadAndOneMissingOrUnknownIsOther`;
    - `everyBuiltInSwitchAndChoiceNamesAKnownCategory`;
    - `aSupersededInstalledVersionIsOfferedThePinAndStillPlays`;
    - `vodkaRdnaIsItsAuthorsGitHubPackageWithEveryFileItsLauncherFetches`.
  - Portar el hunk de 4 líneas de f9dcbaef a `tst_runnerupdate`.
  - Añadir `categoryLabelsAreTheEnglishKeys`: `label(Graphics)=="Graphics"` y `label(Other)=="Other"` sin traductor, y `fromName("nope")==Other`.
  - Python: portar los hunks de `test_check_runner_catalog.py` y `test_pin_runners.py`. Incluir:
    - un pin listado en `supersededVersions` da error;
    - `fetchLists` con una ruta fuera de `fileSha256` da error.
- [ ] **Step 2: Ver que fallan.**
  - `CTEST_ARGS="-R tst_runnercatalog|tst_runners|tst_runnerupdate|tst_controllers"` → FAIL.
  - La suite Python → FAIL.
- [ ] **Step 3: Implementar** lo listado en Files.
  - `RunnerManager` sigue a f9dcbaef:
    - una versión instalada que está en `supersededVersions` recibe el pin como actualización y sigue siendo jugable;
    - no se ofrece «reparar» hacia una versión sustituida.
  - Validar el v0.7.8 completo contra nuestro esquema debe dar 0 errores. Antes daba 207: 203 de `category`, 3 de `fetchLists` y 1 de `fetchLists` + `supersededVersions`.
- [ ] **Step 4: Ctest completo.**
  - El cambio de catálogo de prueba mueve pins. Por ejemplo:
    - clancy v1.6.5→v1.9.1;
    - vodka v0.4.15→v0.7.5;
    - darner v2026.12.04.01→v2026.12.14.08;
    - larp-community v1.3.0→v1.3.1.
  - También quita claves: `fgHudless`, `mouseKeyboard`, `rtOff`, y `sharpen`/`fps`/`mouseCapture`/`fpsLine` de Darner.
  - Toda prueba nuestra sobre el catálogo de prueba que fijaba esos valores se adapta leyéndolos de `Runners::find(id)`, no copiando el número nuevo.
  - Las pruebas con `xsemu_catalog_real` no deben cambiar.
- [ ] **Step 5: Ver que pasan** todo `ctest`, la suite Python y `python scripts/check_runner_catalog.py`.
- [ ] **Step 6: Commit** `Runners: catálogo de prueba v0.7.8, categorías, versiones sustituidas y fetchLists`.

### Task 2: Instalación robusta y «Reparar»

**Files:**
- Modify: `launcher/src/core/RunnerInstall.h`, con `QSet<QString> m_checkedArchives`.
- Modify: `launcher/src/core/RunnerInstall.cpp`: `fetchReleaseFiles` ~l.1013, `then` ~l.1024 y la comprobación del archivo ~l.1059.
- Modify: `launcher/src/core/RunnerManager.cpp`. `lacksFetchedFile` va en el namespace anónimo, y se usa en `status()` justo después de `s.mustUpdate = spec->isBrokenVersion(...)` ~l.709.
- Modify: `launcher/src/pages/RunnersPage.cpp` ~l.810, el texto del botón principal.
- Test: `launcher/tests/tst_runners.cpp`, `launcher/tests/tst_runnerupdate.cpp`.

**Interfaces:**
- Produces: `bool lacksFetchedFile(const RunnerSpec&, const QJsonObject& record)`. Es interna a `RunnerManager.cpp`. Solo es true si se cumple todo esto:
  - el runner es ReleaseAsset con `fetches`;
  - el `"executable"` del registro termina en `spec.executable`;
  - falta algún `fetch.to` bajo la carpeta raíz.

- [ ] **Step 1: Tests que fallan.**
  - `tst_runnerupdate::aCopyAtThePinWithoutAFetchedFileIsOfferedThePinAgain`: se porta de aae31f61 con clancy del catálogo de prueba, junto con el cambio de `installedRecord` que escribe los `fetches`.
    - Tras borrar el último `fetch.to`, `state==UpdateAvailable`, `updateVersion==pinnedVersion()`, `!updateFromUpstream` y `updateVerified`.
    - Tras reescribirlo vuelve a `Installed`.
  - `tst_runnerupdate::aMissingFetchedFileShowsRepairAndStillPlays`: mismo estado.
    - El botón `install-clancy` dice `"Repair"`.
    - Jugar sigue disponible: el ejecutable del registro se resuelve y no hay `mustUpdate`.
  - `tst_runners::anArchiveWithTwoMembersIsHashedOnce`: en `aReleaseFetchesItsFilesIntoThePackage`, dos `fetches` con el mismo zip y miembros distintos.
    - El SHA-256 del zip se calcula 1 vez, no 2.
    - Se cuenta con una línea del registro de instalación por hash de archivo; añadirla si no existe.
  - `tst_runners::cancelBetweenFetchesFinishesOnce`: `cancel()` justo después de `start()` y `QCoreApplication::processEvents()`.
    - `finished` llega exactamente 1 vez con `ok==false`.
    - No hay paso posterior: no se crea la carpeta instalada.
- [ ] **Step 2: Ver que fallan** (`CTEST_ARGS="-R tst_runners|tst_runnerupdate"`).
- [ ] **Step 3: Implementar.**
  - `then` envuelve el siguiente paso en `QTimer::singleShot(0, this, …)` con la guarda `if (m_done || m_cancelled) return;`.
  - La comprobación pasa a `m_checkedArchives.contains(archive) || fileSha256(archive) == fetch.archiveSha256`; en los dos casos se inserta el archivo.
  - El conjunto se vacía al terminar.
  - En `status()`: si `want.version.isEmpty()`, la instalada es el pin (sin distinguir mayúsculas), `s.adoptedProgram.isEmpty()` y `lacksFetchedFile(*spec, rec)`, entonces `s.updateVersion = spec->pinnedVersion()`.
  - El botón dice `XT("Repair")` cuando `UpdateAvailable` y `updateVersion` es igual a la instalada.
- [ ] **Step 4: Ver que pasan**, junto con `aReleaseFetchesItsFilesIntoThePackage` y `anInstalledPinIsNeverDowngraded`.
- [ ] **Step 5: Commit** `Runners: cada archivo se comprueba una vez y una copia sin sus descargas se ofrece reparar`.

### Task 3: VODKA v0.7.5 completo y categorías en nuestro catálogo

**Files:**
- Modify: `runners/catalog.json`.
  - Entrada `vodka`: se fusiona con la de v0.7.8 **sin perder lo nuestro**: name, badge, recommendFor, recommendWhy, requireSha256, tagPattern, mirrors, note, summary, linux, setup y terms.
  - `category` en las 63 filas: larp 18, larp-amd 17, larp-arc 13, vodka 15+.
  - `comments` con fecha 2026-12-16. El de la l.1505 ya no nombra `LARP_SHADER_REPLACE`.
- Modify: `runners/catalog.schema.json`: `category` pasa a `required` en options y settings. El esquema solo valida catálogos JSON; C++ nunca rechaza una fila sin ella.
- Modify, si se quita `rtOff`: la migración de ajustes al arrancar (donde `AppSettings` ya limpia claves antiguas), para borrar `runnerOptions("vodka")["rtOff"]` y las claves `gameOptionKey("vodka","rtOff")` de cada juego.
- Test:
  - `launcher/tests/tst_runnercatalog.cpp`, `tst_customrunner.cpp`, `tst_settings.cpp` (o el test que cubra la migración), y las pruebas de `xsemu_catalog_real` que fijaban opciones de vodka;
  - `scripts/test_check_runner_catalog.py`.

- [ ] **Step 1: Comprobar las decisiones 4, 5 y 9 antes de editar.**
  - **Decisión 4.** Buscar una lectura de `LARP_RT` (no `LARP_RT_*`) en el código de VODKA v0.7.5 (skuza/vodka, etiqueta v0.7.5, fuera de `clearEnvironment`).
    - Si la hay, se conserva `rtOff` con categoría `graphics`.
    - Si no la hay, se quita y se borra la elección en silencio.
    - Si no se puede verificar, se conserva y se avisa en el informe de la tarea.
  - **Decisión 5.** Fuera `LARP_SHADER_REPLACE={installDir}\shader-replace` del `environment` de vodka. Sigue en `clearEnvironment`, como upstream.
  - **Decisión 9.** Se conservan nuestras `note` de los términos «VODKA» e «Intel XeSS SDK 3.0.2». No se copian las de upstream.
- [ ] **Step 2: Tests que fallan.**
  - `tst_runnercatalog::termsKeyIgnoresTheNote`: dos `RunnerSpec` iguales salvo la `note` de un término dan el mismo `termsKey()`; cambiar la `licence` lo cambia.
  - `tst_runnercatalog::vodkaCarriesItsV075Switches` (catálogo real; registrar con `xsemu_catalog_real` en un test que ya lo use, o en un test propio):
    - las opciones `hidePipelineBanner`, `vsync`, `weatherFix`, `rainFix` y `dsSdl` existen;
    - los ajustes `tearing`, `asyncCompute` y `gameLanguage` existen;
    - las resoluciones incluyen `3840x2400`, `3440x1440`, `2560x1600`, `1920x1200`, `1680x1050` y `1280x800`;
    - `frameRate` incluye `20`;
    - `fileSha256` tiene `vodka.exe` y `scripts/get-runtimes.ps1` con los hex de v0.7.8;
    - ningún `environment` contiene `LARP_SHADER_REPLACE`;
    - `clearEnvironment` contiene los 430 nombres de v0.7.8.
  - Mismo test real: toda option y todo setting de los 4 runners tiene una categoría distinta de `Other` salvo `gpuDebug`.
  - `tst_customrunner::aCustomRunnerWithoutACategoryLoadsAsOther`: un runner personalizado con una opción sin `category` carga, y su categoría es `Other`.
  - Si se quita `rtOff`: `aRemovedVodkaSwitchIsForgotten`.
    - Con `rtOff` y `skipIntro` guardados, tras la migración `rtOff` desaparece de `runnerOptions` y de la clave por juego, y `skipIntro` sigue.
    - El entorno de lanzamiento no lleva `LARP_RT=off`.
  - Python:
    - `test_our_catalog_requires_a_category`: quitar la `category` de una fila del catálogo real da error del comprobador;
    - `test_our_larp_amd_is_larpcity`: el `larp-amd` real no tiene `supersededVersions` y su `releaseTag` no empieza por `amd-`.
- [ ] **Step 3: Ver que fallan.**
- [ ] **Step 4: Editar el catálogo.**
  - Las 5 opciones y los 3 ajustes nuevos llevan las etiquetas, variables y categorías de v0.7.8.
  - Las listas de resolución y FPS se toman completas de v0.7.8, con la etiqueta del valor vacío de la nuestra.
  - Se añaden `clearEnvironment`, `fileSha256` y `fetchLists ["scripts/get-runtimes.ps1"]`.
  - Las categorías se reparten así: si la misma clave con la misma variable existe en alguna entrada de v0.7.8, su categoría; si no, a criterio (`console` para Series X/S). `advanced` se queda como está.
  - Canonizar con `runner_catalog.dumps` y pasar `check_runner_catalog.py` y `wording_sweep.py --check`.
- [ ] **Step 5: Ver que pasan** `tst_runnercatalog`, `tst_runners`, `tst_customrunner`, `tst_tuning`, `tst_larpsettings`, `tst_ingame` y la suite Python.
- [ ] **Step 6: Commit** `Catálogo: VODKA v0.7.5 completo y categoría en cada ajuste de nuestros runners`.

### Task 4: Desplazamiento táctil y barras de 16 px

**Files:**
- Create: `launcher/src/widgets/TouchScroll.h`, `launcher/src/widgets/TouchScroll.cpp`, desde 8880bc9b.
- Modify:
  - `launcher/src/main.cpp`: `TouchScroll::install(app)` justo después de `SmoothScroll::install(app)` ~l.79;
  - `launcher/src/theme/Theme.h`: `Metrics::ScrollBar = 16`, `Metrics::ScrollBarHandleMin = 56`;
  - `launcher/src/theme/Theme.cpp`, el bloque `QScrollBar` ~l.345;
  - `launcher/src/pages/RunsWithPicker.cpp`, ~l.232, el `pixelMetric` de `m_list->verticalScrollBar()`;
  - `launcher/CMakeLists.txt`, o donde se listen los widgets;
  - `launcher/tests/CMakeLists.txt`;
  - `AGENTS.md` (rutas nuevas).
- Create: `launcher/tests/tst_scrolling.cpp`, desde 8880bc9b.

**Interfaces:**
- Produces: `namespace TouchScroll { void install(QApplication&); }`

- [ ] **Step 1: Tests que fallan.**
  - `tst_scrolling` entero:
    - `barIsWideWithALongHandle(_data)`;
    - `everyScrollAreaTakesTouch`;
    - `swipeScrollsTheContent`;
    - `tapClicksAButton`;
    - `swipeFromAButtonDoesNotClick`;
    - `tapThenSwipeFromTheSameSpot`;
    - `doubleTapIsADoubleClick`;
    - `tapStopsAFlick`;
    - `mouseWorksAsBefore`.
  - Añadir `barsUseThePaletteAccent` (decisión 6): la hoja de estilo de la aplicación contiene `width: 16px` y, en la regla `QScrollBar::handle:hover`, `css(p.accent)` de la paleta activa. No contiene los colores fijos de upstream.
- [ ] **Step 2: Ver que fallan** (`CTEST_ARGS="-R tst_scrolling"`).
- [ ] **Step 3: Implementar.**
  - Copiar `TouchScroll` tal cual, con su cabecera de licencia.
  - Reescribir nuestro bloque `QScrollBar` con las medidas de upstream y estos tokens:
    - carril `withAlpha(p.text3, 0.12)`;
    - asa `p.borderStrong`;
    - hover y pressed `p.accent`.
- [ ] **Step 4: Ver que pasan**, más `tst_smoothscroll` o el test de desplazamiento que ya exista y `tst_quiet`.
- [ ] **Step 5: Commit** `Interfaz: desplazamiento táctil y barras de 16 px con el acento de la paleta`.

### Task 5: Runners en una línea

**Files:**
- Modify:
  - `launcher/src/pages/RunnersPage.cpp`, `.h`: tira plegable en `RunnerCard`, más `refreshStrip`, `anyExpanded()`, `refreshExpandAll()` y `Button* m_expandAll` (objectName `expandAllRunners`);
  - `launcher/src/core/AppSettings.h`, `.cpp`;
  - `launcher/src/widgets/Button.h`: `QString iconName() const`;
  - `launcher/src/widgets/Shell.h`: `QWidget* header() const { return m_header; }`;
  - `launcher/src/app/DevLever.cpp`: estados `runners-expanded`, `runners-expanded-all`, `runners-attention` y `runners-building`;
  - `launcher/tests/CMakeLists.txt`;
  - `AGENTS.md`.
- Create: `launcher/tests/tst_runnerspage.cpp`, desde 13f46b2e, sobre el catálogo de prueba.
- Test: los hunks de 13f46b2e en `tst_customrunner.cpp` (+6), `tst_runnerupdate.cpp` (+12), `tst_runnerstate.cpp` (+1) y `tst_ingame.cpp` (+1).

**Interfaces:**
- Produces (`AppSettings`):
  - `RunnersExpanded = "runners/expanded"`;
  - `QStringList expandedRunners() const`;
  - `void setExpandedRunners(const QStringList&)`, que guarda la lista aunque esté vacía;
  - `void setRunnerExpanded(const QString& id, bool open)`;
  - `bool hasExpandedRunners() const`: la clave existe;
  - `void forgetExpandedRunners()`: borra la clave.
- ObjectNames por tarjeta: `runnerToggle-<id>` (chevron), `rowAction-<id>`, `runnerVersion-<id>`, `runnerStatus-<id>` y `runnerAttention-<id>`.

- [ ] **Step 1: Tests que fallan.**
  - `tst_runnerspage` de upstream, sin cambios de aserciones: su `init()` guarda una lista vacía, así que todo empieza plegado. Los tests son:
    - `theExpandedListSurvivesTheSettingsFile`, que además comprueba `hasExpandedRunners()` tras `setExpandedRunners({})`;
    - `cardsStartShutAsOneStripWithTheirMainAction`;
    - `aClickOnTheStripOrTheChevronOpensAndShutsIt`;
    - `theChevronOpensItFromTheKeyboard`;
    - `expandAllOpensEveryCardAndCollapseAllShutsThem`;
    - `openCardsComeBackAfterARestart`;
    - `whatNeedsThePlayerIsNamedOnAShutCard`.
  - Añadir `withNothingStoredTheInstalledAndTheRecommendedStartOpen` (decisión 7).
    - Con `forgetExpandedRunners()` y darner instalado (`simulateForScreenshot`), están abiertas exactamente las tarjetas de `{darner} ∪ {RunnerUi::recommendation(s).runnerId}` (sin el vacío).
    - Tras pulsar el chevron de clancy, `hasExpandedRunners()` y la lista guardada es la abierta en pantalla.
  - Añadir `aCopyToRepairShowsRepairInTheStrip`: el estado de Task 2 muestra `rowAction-clancy` con texto `"Repair"`.
- [ ] **Step 2: Ver que fallan** (`CTEST_ARGS="-R tst_runnerspage"`).
- [ ] **Step 3: Implementar** siguiendo 13f46b2e, en `RunnersPage` o en un widget de fila, a criterio.
  - La tira muestra chevron, nombre, chips, versión y acción principal: Instalar, Actualizar, Reparar o Reintentar.
  - Lo que necesita al jugador se nombra con la tarjeta plegada: «Setup needed», «Setup failed», «Needs %1» e «Install failed», con tooltip.
  - Accesibilidad: el chevron dice «Show %1's details» o «Hide %1's details» y tiene `Qt::TabFocus`.
  - Estado inicial: sin la clave, instalados más recomendado; con la clave, lo guardado.
- [ ] **Step 4: Ver que pasan** `tst_runnerspage`, `tst_runnerupdate`, `tst_customrunner`, `tst_runnerstate` y `tst_ingame`.
- [ ] **Step 5: Commit** `Runners: cada runner en una línea, con desplegar/plegar todo y la elección recordada`.

### Task 6: Página de ajustes del juego

**Files:**
- Create: `launcher/src/pages/GameSettingsPage.h`, `.cpp`, desde c6b35262 y adaptados.
- Modify:
  - `launcher/src/core/GameOverrides.h`, `.cpp`;
  - `launcher/src/pages/GameDetailsPage.cpp`, `.h`: la tarjeta `overridesCard` ~l.527 pasa a resumen, y `refreshOverrides()` ~l.1172;
  - `launcher/src/shell/MainWindow.cpp`, `.h`, `Page.h` (`GameSettings` al final del enum) y `Sidebar.cpp`;
  - `launcher/src/widgets/SearchBox.h`, `.cpp`: `setHint`;
  - `launcher/src/app/DevLever.cpp`: `details-settings-summary`, `game-settings`, `game-settings-modified` y `game-settings-switched`;
  - `launcher/src/core/GraphicsPreset.h` (comentario);
  - CMake y `AGENTS.md`.
- Test: `launcher/tests/tst_ingame.cpp`, `tst_settings.cpp` ~l.431, `tst_whathappened.cpp`.

**Interfaces:**
- Produces (`GameOverrides`):
  - `enum class DefaultFrom { Runner, RunnersPage, Settings, Core };`
  - Row gana estos campos:
    - `SettingCategory category = Other`;
    - `QString launch`: variable o `"settings.ini"`;
    - `DefaultFrom defaultFrom = Runner`;
    - `QString defaultText`: el valor ya traducido, sin «Default (…)»;
    - `bool switchDefault = false`;
    - `bool f10 = false`;
    - `bool advanced = false`.
  - Funciones y tipos:
    - `bool isSwitch() const` y `bool switchOn() const`;
    - `QString valueText(const Row&)`;
    - `bool matches(const Row&, const QString& query)`, que busca en etiqueta, ayuda y `launch`;
    - `struct Category { SettingCategory category; int rows = 0; int modified = 0; };`
    - `QList<Category> categories(const QList<Row>&, const QString& query = {}, bool modifiedOnly = false, bool showAdvanced = false)`;
    - `struct RunnerSwitch { QList<Row> kept; QList<Row> left; };`
    - `RunnerSwitch runnerSwitch(const AppSettings&, const QString& titleId, const RunnerSpec* from, const RunnerSpec* to)`;
    - `QString switchNotice(const RunnerSwitch&, const QString& fromName, const QString& toName)`, cuyas listas usan `QLocale().createSeparatedList`.
  - Los grupos Core se asignan con `coreCategory(group)`:
    - GPU → Graphics;
    - Present, Window y Overlay → Display;
    - Input → Controls;
    - System → Console.
- Produces: `GameSettingsPage` con:
  - `setGame(const Game&)`, `game()`, `runsWith()` y `searchBox()`;
  - `setModifiedOnly(bool)` y `modifiedOnly()`;
  - `setShowAdvanced(bool)` y `showAdvanced()`;
  - `showCategory(SettingCategory)` y `category()`;
  - `notice()` y `askResetAll()`;
  - señales `back()` y `manageRunners()`.
- Produces: `MainWindow::showGameSettings(const Game&)` y `gameSettingsPage()`, y la señal `GameDetailsPage::openSettings(const Game&)`.

- [ ] **Step 1: Tests que fallan.**
  - Portar los 5 de upstream a `tst_ingame`, con nuestros textos:
    - `gameSettingsOpensFromDetailsWithItsSummary`;
    - `categoriesCountTheRowsAndSearchFindsLaunchVariables`;
    - `modifiedOnlyListsChangesAndResetAllAsksFirst` (botón «Reset all», que antes era «Use defaults»);
    - `aRunnerChangeSaysWhatCarriedOver`;
    - `gameSettingsFitsTheSmallestWindow`.
  - Añadir:
    - `f10SettingsAreMarkedAndLaunchFromSettingsIni` (decisión 3). Para un runner con `LarpSettingsSync::inEffect`, cada fila cuya clave está en `covered(...)` cumple:
      - `row.f10`;
      - `row.launch=="settings.ini"`;
      - en la página, una etiqueta `f10Note` con `XT("Also changed in the F10 menu.")`.
    - `advancedRowsWaitForShowAdvanced` (decisión 2):
      - con vodka, `categories(rows)` no cuenta las filas `advanced`;
      - tras `setShowAdvanced(true)` sí, y en la misma categoría (no hay categoría «avanzadas»);
      - cada fila avanzada lleva la marca `advancedMark`.
    - `defaultsAndListsReadWellInSpanish`: con `Language::install(app, "es")`:
      - ninguna etiqueta de la página contiene `"Default ("` ni `" and "`;
      - el origen de cada fila sale de `defaultFrom` y `defaultText`;
      - `switchNotice` con 3 filas contiene `" y "`.
      
      Restaurar el idioma al final, como `tst_larpsettings` ~l.726.
    - `riskNotesPinnedConsoleAndPresetStay`:
      - la ayuda de una opción marcada por `GameTuning::riskyOptionWhy` incluye ese texto;
      - con un runner de consola fijada, `notice()` o la fila de consola dice `XT("%1 supports %2 only, so this game always starts as %2.")`;
      - la nota del preset de Series X sigue en su fila.
  - Actualizar:
    - `overrideRowsFollowTheRunner` ~l.1011;
    - los usos de «Use defaults» (~l.884, ~l.1141, `tst_settings` ~l.431 si es el mismo botón);
    - `overridesCard` ~l.983, que ahora es el resumen.
- [ ] **Step 2: Ver que fallan** (`CTEST_ARGS="-R tst_ingame|tst_settings|tst_whathappened"`).
- [ ] **Step 3: Implementar** siguiendo c6b35262, con estos cambios:
  - **Origen del valor por defecto.** `defaultFromLabel` y su regex no se portan. `GameOverrides::rows()` rellena `defaultFrom` y `defaultText` al construir cada fila (`onOffRow`, `coreRow`, consola y elecciones con valor vacío).
  - **Listas.** `listed()` usa `createSeparatedList`. «y %1 más» va con `XT`.
  - **Cabeceras de avanzadas.** Fuera la cabecera `XT("%1: advanced variables")`. Las filas `advanced` van en su categoría, ocultas hasta «Show advanced» y con marca.
  - **Lo que se queda en la ficha del juego.** El resumen «Game settings» («%n settings changed», botón «Game settings», objectName `openGameSettings`) conserva debajo lo que no son ajustes, con sus objectNames, porque `tst_whathappened` los usa:
    - `addMemoryAssistant`;
    - `addLarpSyncNotice`;
    - `addStreamlineOffer`;
    - `addPcScan`.
  - **Nota de consola fijada.** Pasa a la fila de consola de la página.
  - **«Reset all».** Pide confirmación antes de borrar.
- [ ] **Step 4: Ver que pasan** `tst_ingame`, `tst_settings`, `tst_whathappened`, `tst_larpsettings`, `tst_tuning`, `tst_streamline` y `tst_quiet`.
- [ ] **Step 5: Commit** `Ajustes del juego: página propia con categorías, búsqueda y solo cambiados`.

### Task 7: Partidas de vodka-rdna en la detección (opcional)

**Files:**
- Modify: `launcher/src/core/RunnerDetect.cpp`, en `scan()` junto a las líneas «VODKA in %1»: appData ~l.521-524 y prefijos de Wine ~l.540-541.
- Test: `launcher/tests/tst_runnerdetect.cpp`.

- [ ] **Step 1: Test que falla:** `findsVodkaRdnaSaves`, autocontenido en su propio `m_pc`, porque `findsEachKind` exige 4 casas de partidas.
  - Una partida en `<appData>/app.vglalala.vodka-rdna/data/...` hecha con los helpers `save`/`slot` aparece como casa «vodka-rdna in %1».
  - vodka-rdna no aparece como runner detectado (`byId(found, "vodka-rdna")` nulo).
- [ ] **Step 2: Ver que falla.**
- [ ] **Step 3: Implementar** solo las llamadas `addSaves(...)` de 7199faa6. No se portan `vodkaRdnaPackage` ni `readFirstLine`. La importación copia, nunca mueve.
- [ ] **Step 4: Ver que pasan** `tst_runnerdetect` y `tst_saves` o el de importación de partidas.
- [ ] **Step 5: Commit** `Partidas: se detectan las de vodka-rdna para importarlas`.

### Task 8: Traducciones, CHANGELOG y verificación completa

- [ ] **Step 1: Traducciones.**
  - Pasar `python scripts/i18n_sync.py --check` y poner cada texto nuevo de T1–T7 en `scripts/i18n_data/bloque2.list` y `bloque2.blocks`. Incluye:
    - las categorías;
    - las etiquetas nuevas de VODKA (idiomas, resoluciones y opciones);
    - «Repair», «Expand all» / «Collapse all» y los textos de la tira;
    - «Game settings», «Reset all», «Show advanced», «Modified only», los avisos de cambio de runner y el resumen.
  - Aplicar con `python scripts/i18n_apply_blocks.py scripts/i18n_data/bloque2.list scripts/i18n_data/bloque2.blocks`.
  - En español: «Desplegar todo» / «Plegar todo», «Reparar», «Ajustes del juego», «Restablecer todo», «Mostrar avanzadas», «También se cambia en el menú F10».
  - `--check` en verde.
- [ ] **Step 2: `CHANGELOG.md`**, sección «Sin publicar», con lo que nota el jugador:
  - VODKA v0.7.5 con sus opciones nuevas;
  - instalar más rápido y «Reparar» si faltan sus runtimes;
  - desplazamiento táctil;
  - runners en una línea;
  - página de ajustes del juego con búsqueda;
  - partidas de vodka-rdna importables.
  
  Mencionar a upstream (XSEmu v0.7.4–v0.7.8) como origen.
- [ ] **Step 3: Verificación.**
  - Build completo y `ctest` sin `CTEST_ARGS`.
  - Las cuatro comprobaciones Python de Global Constraints.
  - Mismo número de pruebas o más, sin fallos nuevos salvo `tst_quiet`/`tst_perf` a baja prioridad.
  - `git grep` de `rtOff`/`LARP_SHADER_REPLACE` en `environment` según lo decidido en T3.
- [ ] **Step 4: Commit** `Bloque 2: traducciones y CHANGELOG`.
