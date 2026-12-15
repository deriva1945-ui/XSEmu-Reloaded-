# Bloque 1 · Runners al día — plan de implementación

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** larp se instala y actualiza desde su servidor Forgejo nuevo verificado con `SHA256SUMS.txt`, VODKA pasa a la v0.7.5, instalar pone la última estable verificada y el mod menu se habilita en VODKA.

**Architecture:** Se reutiliza lo que ya tiene `RunnerSpec` (forge Gitea/Forgejo, `mirrors`, `channels`, `requireSha256`, zip UPDATE). Se añade la lectura de `SHA256SUMS.txt` en `RunnerUpdate`, un patrón opcional de nombre de zip (`assetPattern`), el cambio de `RunnerManager::target()` para instalaciones nuevas y un refresco corto antes de instalar.

**Tech Stack:** Qt 6.8 / C++17 (MSVC, Ninja), QtTest, Python 3 (scripts del catálogo).

**Spec:** `docs/superpowers/specs/2026-12-15-runners-al-dia-design.md`

## Global Constraints

- Nunca abrir el juego, el lanzador ni ningún runner para probar. Solo pruebas automáticas con servidores locales falsos (los de `launcher/tests/tst_runnerupdate.cpp`).
- No publicar, no crear tags, no hacer push. Commits locales en la rama `bloque1-runners`.
- Commits en español, autor `DerivARK2019 <deriva1945-ui@users.noreply.github.com>`, terminando en `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- Compilar a baja prioridad: `cmd /c start /low /wait /b "" "<scratchpad>\build\build-release.cmd"` (Ninja, `CMAKE_BUILD_PARALLEL_LEVEL=4`, `ctest -j 2`). Filtrar pruebas con `CTEST_ARGS=-R <nombre>`.
- Todo texto nuevo visible pasa por `XT(...)` y se traduce a los 13 idiomas; `python scripts/i18n_sync.py --check` en verde. Nunca ejecutar `textos.py`.
- El catálogo se mantiene canónico (`runner_catalog.dumps`) y `python scripts/check_runner_catalog.py` en verde.
- Fallos conocidos que no son regresiones: `tst_perf` y `test_the_linux_appimage_is_published_with_its_own_entry`.
- Mantener créditos y licencias; no tocar los archivos del paquete AlicuecanoV6 que llevan huella.

## Review Focus

1. `SHA256SUMS.txt` con mayúsculas, `*nombre`, CRLF, líneas en blanco o basura: debe leer bien las líneas válidas e ignorar el resto (test en Task 1).
2. Un `SHA256SUMS.txt` que no lista el zip elegido, o que no se puede descargar: con `requireSha256` la versión no se ofrece ni se instala (Task 1).
3. Un `SHA256SUMS.txt` servido por el espejo `git.gtahub.st` nunca cuenta como verificado (Task 1).
4. Sin red al pulsar Instalar: no se queda colgado más de 8 s y se instala el pin (Task 4).
5. Una etiqueta de prueba (`v1.4-rc.1`) nunca se instala por defecto, ni en instalación nueva ni como actualización, salvo con el canal activado (Tasks 2 y 4).

---

### Task 1: Huellas desde `SHA256SUMS.txt`

**Files:**
- Modify: `launcher/src/core/RunnerUpdate.h`, `launcher/src/core/RunnerUpdate.cpp` (`readRelease` ~l.217, `readReleaseList`, `readNewestOwnRelease` ~l.365, `pickUpdateAsset` ~l.190, `answer` ~l.609)
- Test: `launcher/tests/tst_runnerupdate.cpp`

**Interfaces:**
- Produces: `static QHash<QString, QString> RunnerUpdate::parseSha256Sums(const QByteArray& text)` → nombre de archivo → hex en minúsculas.
- Produces: `QString RunnerUpdate::Entry::sumsUrl` (URL del asset `SHA256SUMS.txt` de la versión elegida; vacío si no hay).

- [ ] **Step 1: Tests que fallan** en `tst_runnerupdate.cpp`:
  - `parsesASha256SumsFile`: texto `"646510D4...D7A8  larp-v1.3.1-windows-FULL.zip\r\n\r\nbasura\nabc  corto.zip\n8e0461e4...da96 *larp.exe\n"` → `size()==2`, la clave `larp-v1.3.1-windows-FULL.zip` vale el hex en minúsculas, `larp.exe` está, `corto.zip` no.
  - `aForgeReleaseIsVerifiedByItsSha256Sums`: servidor falso Gitea (`spec.forge` = servidor local) con una versión sin `digest` y un asset `SHA256SUMS.txt` que lista el zip FULL y el UPDATE → `entry.verified()`, `entry.sha256` y `entry.updateSha256` iguales a los de la lista.
  - `sumsThatDoNotListTheZipLeaveItUnverified`: misma versión, la lista no nombra el zip → con `requireSha256` no se ofrece versión (`entry(id).version().isEmpty()`).
  - `sumsServedByAMirrorAreNotTrusted`: la casa propia responde 503, el espejo sirve versión y `SHA256SUMS.txt` → `entry.from` es el espejo y `entry.sha256` vacío.
  - `aMissingSumsFileLeavesItUnverified`: el asset `SHA256SUMS.txt` devuelve 404 → como el caso «no lista el zip», y la comprobación termina (no queda pendiente).

- [ ] **Step 2: Ejecutar y ver que fallan.** `CTEST_ARGS=-R tst_runnerupdate` → FAIL (no compila o asserts).

- [ ] **Step 3: Implementar.**
  - `parseSha256Sums`: por línea, `^([0-9A-Fa-f]{64})\s+\*?(.+?)\s*$`; hex a minúsculas; el resto se ignora.
  - Al leer una versión (`readRelease` y la lista) guardar en `Entry::sumsUrl` el `browser_download_url` (pasado por `downloadable`) del asset llamado exactamente `SHA256SUMS.txt`.
  - `pickUpdateAsset`: aceptar el UPDATE aunque no tenga `digest` si hay `sumsUrl`; si al final queda sin huella, se descarta como hoy.
  - `readNewestOwnRelease`: con `requireSha256`, una versión sin digest pero con `sumsUrl` sigue siendo candidata; la comprobación final se hace tras leer las sumas.
  - `answer()`: si la respuesta es de la casa propia (`pending.home == 0`), la versión elegida no tiene `sha256` y hay `sumsUrl`, hacer un segundo GET (mismo User-Agent, `++m_outstanding`), rellenar `sha256` / `updateSha256` con `parseSha256Sums` y guardar la entrada después; si con `requireSha256` sigue sin huella, la entrada queda sin versión. Desde un espejo no se piden sumas (sigue la regla de `entry.sha256.clear()`).

- [ ] **Step 4: Ejecutar y ver que pasan**, junto con el resto de `tst_runnerupdate` (incluido `channelsShaAndTheUpdateArchive`).

- [ ] **Step 5: Commit** `Runners: huellas desde SHA256SUMS.txt en servidores Gitea/Forgejo`.

### Task 2: Un zip por gráfica con etiqueta compartida

**Files:**
- Modify: `launcher/src/core/Runner.h` (`assetPattern` junto a `tagPattern`), `launcher/src/core/RunnerCatalog.cpp` (leer `assetPattern`, validar que compila como regex), `launcher/src/core/RunnerUpdate.cpp` (`pickAsset` ~l.139)
- Modify: `scripts/check_runner_catalog.py` (aceptar `assetPattern`, comprobar que compila y que el `assetName` del pin lo cumple)
- Test: `launcher/tests/tst_runnerupdate.cpp`, `scripts/test_check_runner_catalog.py` (o el test del catálogo que ya exista)

**Interfaces:**
- Produces: `QString RunnerSpec::assetPattern` — regex anclada del nombre del zip completo; vacío = comportamiento de hoy.

- [ ] **Step 1: Tests que fallan:**
  - `aSharedTagPicksEachBuildsOwnZip`: versión `v1.3.2` con los 9 assets de la v1.3.1 renombrados (`larp-v1.3.2-windows-FULL.zip`, `-UPDATE`, `larp-v1.3.2-amd-windows-amd-FULL.zip`, `-UPDATE`, `...-arc-windows-arc-...`, `...-linux-linux-...`, `SHA256SUMS.txt`) → la spec NVIDIA elige `larp-v1.3.2-windows-FULL.zip` y su UPDATE; la AMD `larp-v1.3.2-amd-windows-amd-FULL.zip`; la Arc la suya.
  - `aReleaseCandidateFindsItsZipByPattern`: versión `v1.4-rc.1` con `larp-v1.4-amd-rc.1-windows-amd-FULL.zip` y la spec AMD en canal `rc` con `assetPattern` `larp-v[0-9.]+(-amd)?(-rc\.\d+)?-windows-amd-FULL\.zip` → la elige.
  - `aTwoPartReleaseCandidateIsNewer`: `RunnerUpdate::isNewerTag("v1.4-rc.1", "v1.3.1")` es `true` y `isNewerTag("v1.4-rc.1", "v1.4")` es `false`.
  - Python: un `assetPattern` que no compila o que el `assetName` del pin no cumple → error del comprobador.
- [ ] **Step 2: Ver que fallan.**
- [ ] **Step 3: Implementar.** En `pickAsset`, después de nombre exacto y renombrado por etiqueta, y antes del «shape», si `assetPattern` no está vacío tomar el único asset subido cuyo nombre lo cumple (anclado). Si `isNewerTag` falla con dos componentes, arreglar `ReleaseVersion::parse` para aceptar `vX.Y[-sufijo]`.
- [ ] **Step 4: Ver que pasan** (C++ y `python -m unittest discover -s scripts -p "test_*.py"`).
- [ ] **Step 5: Commit** `Runners: patrón de nombre de zip para builds que comparten etiqueta`.

### Task 3: Catálogo — larp en su servidor, larp-arc y VODKA v0.7.5

**Files:**
- Modify: `runners/catalog.json` (entradas `larp`, `larp-amd`, `vodka`; nueva `larp-arc` justo detrás de `larp-amd`)
- Modify si hace falta: tests que fijan valores del catálogo real (`launcher/tests/tst_runnercatalog.cpp`, `scripts/test_*.py`), `THIRD_PARTY.md`, `CREDITOS.md` (larp-arc, mismo autor y licencia)

- [ ] **Step 1: Editar el catálogo** con los valores del spec (tabla de huellas):
  - `larp`: `forge` `https://git.larpcity.xyz`, `repo` `larpcity/larp`, `source` el que admita el comprobador para un servidor propio (no `github`; etiqueta `LarpCity`, url `https://git.larpcity.xyz/larpcity/larp`), `mirrors` `[{"forge":"https://git.gtahub.st","repo":"github/git.larpcity.xyz--larpcity--larp"}]`, `releaseTag` `v1.3.1`, `assetName` `larp-v1.3.1-windows-FULL.zip`, `assetSha256` y `fileSha256["Larp/bin/larp.exe"]` de la tabla, `tagPattern` `v\d+\.\d+(\.\d+)?`, `assetPattern` `larp-v[0-9.]+(-rc\.\d+)?-windows-FULL\.zip`, canales `rc`/`pre` con `tagPattern` de dos o tres componentes.
  - `larp-amd`: igual, con su zip, sus huellas, `tagPattern` `v\d+\.\d+(\.\d+)?(-amd(\.\d+)?)?`, `assetPattern` `larp-v[0-9.]+(-amd)?(-rc\.\d+)?-windows-amd-FULL\.zip`; ya no son pre-releases.
  - `larp-arc`: copia de `larp-amd` con `id` `larp-arc`, nombre `larp (LarpCity) · Intel Arc`, `badge` `Intel Arc`, sin `recommendFor`, su zip y sus huellas, `assetPattern` `...-windows-arc-FULL\.zip`, y `executable` `Larp/bin/larp.exe`.
  - `vodka`: `releaseTag` `v0.7.5`, `assetSha256` `7470b853…6607`, `mirrors` `[{"forge":"https://git.gtahub.st","repo":"skuza/vodka"}]`, nombre y `summary`/comentarios sin «solo NVIDIA» (AMD experimental desde v0.7.0); `recommendFor` sigue `nvidia`. Comprobar en las notas de la v0.7.5 que el zip mantiene `vodka.exe` en la raíz y que `fetches` sigue valiendo; lo nuevo (Frame Warp, DLSS 5) queda para el bloque 3.
  - Actualizar los `comments` de cada entrada con fecha 2026-12-15 y de dónde sale cada huella.
- [ ] **Step 2: Canonizar y comprobar:** `python scripts/runner_catalog.py` (o la vía de `runner_catalog.dumps` que use el repo) y `python scripts/check_runner_catalog.py` → sin errores.
- [ ] **Step 3: Ajustar los tests** que fijaban v1.2.3 / v1.2.4-amd / v0.5.4 o la lista de ids, y pasar `tst_runnercatalog`, `tst_runners`, `tst_runnerdetect` y la suite Python.
- [ ] **Step 4: Commit** `Catálogo: larp desde git.larpcity.xyz (v1.3.1), larp para Intel Arc y VODKA v0.7.5`.

### Task 4: Instalar pone la última estable verificada

**Files:**
- Modify: `launcher/src/core/RunnerManager.cpp` (`target()` ~l.736), `launcher/src/core/RunnerManager.h`
- Modify: `launcher/src/pages/RunnersPage.cpp` (botón Instalar de un runner no instalado) y cualquier otro punto que empiece una instalación nueva (asistente de primer arranque: buscar llamadas a `RunnerManager::install` con nada instalado)
- Test: `launcher/tests/tst_runnerupdate.cpp`

**Interfaces:**
- Produces: `void RunnerManager::refreshThenInstall(const QString& id, int timeoutMs, std::function<void(bool ok, const QString& error)> done)` — si `RunnerUpdate::checkedAt()` es inválido o tiene más de 1 h, pide la comprobación de ese runner y espera a que termine o a `timeoutMs` (8000 en la UI); después llama a `install(id, ...)`.

- [ ] **Step 1: Tests que fallan:**
  - Sustituir `aFreshInstallStillTakesTheCompiledPin` por `aFreshInstallTakesTheNewestVerifiedRelease`: nada instalado, comprobación con versión estable más nueva y verificada → `status(id).updateVersion`/la instalación usa esa versión y su zip.
  - `aFreshInstallKeepsThePinWhenTheNewestIsUnverified` (con `requireSha256`).
  - `aFreshInstallKeepsThePinWhenTheNewestIsBroken` (`brokenVersions`).
  - `aFreshInstallNeverTakesAReleaseCandidate`: la más nueva es `v1.4-rc.1` y el canal es el normal → pin.
  - `refreshThenInstallGivesUpAfterItsTimeout`: servidor que no responde, `timeoutMs` 300 → `done` llega en < 2 s e instala el pin.
- [ ] **Step 2: Ver que fallan.**
- [ ] **Step 3: Implementar.** En `target()`, en la rama de «nada instalado» (no en la de versión rota ni `kCustomVersion` de un runner propio), aplicar la misma regla que para una actualización: tomar la de arriba si `!isBrokenVersion`, `isNewerTag(upstream, pin)` y `(!requireSha256 || entry.verified())`, con `want.upstream = true` y `want.verified`. `refreshThenInstall` usa `RunnerUpdate::check({spec})`, la señal de fin de comprobación y un `QTimer::singleShot(timeoutMs)`, lo que ocurra antes, una sola vez. En la UI, el botón muestra «Buscando la última versión…» mientras espera.
- [ ] **Step 4: Ver que pasan**, junto con `anInstalledPinIsNeverDowngraded` y `theCardPicksAVersionAndRollsBack`.
- [ ] **Step 5: Commit** `Runners: instalar pone la última versión estable verificada`.

### Task 5: Mod menu en VODKA y larp-arc

**Files:**
- Modify: `launcher/src/core/ModMenu.cpp` (`appliesTo` ~l.192 y dónde decide la carpeta del programa), `launcher/src/core/XsemuImport.cpp` (`modMenuProgramDir`) si no encuentra `vodka.exe` en la raíz
- Modify: lo que lea `"runner"` de `mods/AlicuecanoV6/paquete.json`; cambiar `paquete.json` solo si no forma parte de lo que se comprueba por huella
- Modify: la UI donde se muestra el mod menu, para el aviso «Sin probar con VODKA: si falla, desactívalo y avísanos»
- Test: `launcher/tests/tst_modmenu.cpp`, `launcher/tests/tst_modmenuplay.cpp`

- [ ] **Step 1: Tests que fallan:** `appliesToVodkaAndIntelArc` (`appliesTo("vodka")`, `appliesTo("larp-arc")` true; `appliesTo("xsemu-core")` false); `installsBesideVodkaExe` (runner falso con `vodka.exe` en la raíz → `xinput1_4.dll` y `shvi\` junto a él, el `xinput1_4.dll` previo guardado como copia); `playWithVodkaSetsTheMenusDataVariable` (`ALICUECANOV6_DATOS` presente al lanzar el runner falso `vodka`).
- [ ] **Step 2: Ver que fallan.**
- [ ] **Step 3: Implementar** lo mínimo: ampliar `appliesTo`, la carpeta del programa para VODKA (la de `vodka.exe`), y el aviso traducido.
- [ ] **Step 4: Ver que pasan** con todo `tst_modmenu*`.
- [ ] **Step 5: Commit** `Mod menu: también con VODKA y larp para Intel Arc`.

### Task 6: Traducciones y verificación completa

- [ ] **Step 1:** `python scripts/i18n_sync.py --check`; traducir a los 13 idiomas cada texto nuevo de las tareas 1–5.
- [ ] **Step 2:** Build completo + `ctest` (sin `CTEST_ARGS`) + `python -m unittest discover -s scripts -p "test_*.py"`. Mismo número de pruebas o más, sin fallos nuevos aparte de los conocidos.
- [ ] **Step 3:** Añadir al `CHANGELOG.md`, sección «Sin publicar», lo que nota el jugador (larp desde su servidor nuevo, Intel Arc, VODKA 0.7.5, instalar pone la última, mod menu con VODKA en pruebas).
- [ ] **Step 4: Commit** `Bloque 1: traducciones y CHANGELOG`.
