# Bloque 1 · Runners al día — diseño

Aprobado por el usuario el 2026-12-15 («Empieza»). Primer bloque de la gran actualización (bloques 0–9).
No se publica ninguna versión hasta que todo el conjunto esté fino.

## Por qué

- LarpCity se fue de GitHub (`github.com/larpcity/larp` da 404) a su propio servidor Forgejo/Gitea,
  `https://git.larpcity.xyz/larpcity/larp`. Hoy el lanzador no puede instalar ni actualizar larp.
- VODKA (`skuza-oss/vodka`) va por la v0.7.5 y el catálogo la tiene fijada en la v0.5.4. Es el runner que
  más rinde y el que el usuario quiere priorizar.
- El usuario quiere que instalar un runner ponga siempre la versión más nueva, no la fijada.
- El usuario quiere el mod menu (AlicuecanoV6) también en VODKA.

## Qué cambia

1. **larp desde su servidor nuevo.** `larp` y `larp-amd` pasan a `forge: https://git.larpcity.xyz`,
   `repo: larpcity/larp`, con la copia de `git.gtahub.st` (`github/git.larpcity.xyz--larpcity--larp`) como
   espejo de reserva. Pin v1.3.1 para las dos.
2. **Huellas desde `SHA256SUMS.txt`.** Gitea/Forgejo no publican la huella de cada archivo; cada versión
   de LarpCity trae un `SHA256SUMS.txt`. El comprobador de actualizaciones lo lee del servidor propio y
   toma de ahí la huella del zip completo y del zip UPDATE. Lo que venga de un espejo sigue sin verificar,
   como hoy.
3. **Una versión, un zip por gráfica.** Desde la v1.3.1 NVIDIA, AMD, Intel Arc y Linux comparten etiqueta
   (`v1.3.1`) y se distinguen por el nombre del zip. Cada entrada elige su zip por nombre. Nueva entrada
   `larp-arc` (Intel Arc).
4. **VODKA v0.7.5.** Pin nuevo y fuera el texto de «solo NVIDIA» (soporta AMD de forma experimental desde
   la v0.7.0). El espejo `git.gtahub.st` `skuza/vodka` (el que usa su propio actualizador) queda como reserva.
   VODKA sigue recomendado para NVIDIA y larp-amd para AMD.
5. **Instalar pone la última estable.** En una instalación nueva, si la comprobación conoce una versión
   estable más nueva que el pin, que no está marcada como rota y está verificada por huella, se instala
   esa. Si la comprobación es vieja (más de 1 h) se refresca antes, esperando como mucho 8 s. Sin red,
   sin huella o con fallo, se instala el pin. Las versiones de prueba solo con el canal ya existente
   («Release candidates» / «All pre-releases»).
6. **Mod menu en VODKA y en larp-arc**, con un aviso de «sin probar en VODKA» hasta que el usuario lo
   confirme en el juego.

## No objetivos

- Ajustes propios de VODKA (DLSS 5, Frame Warp, etc.), sus runtimes nuevos y el estilo de su pantalla
  «Jugar»: bloque 3.
- Cambios de la versión de zortos (vodka-rdna, `supersededVersions`, categorías): bloque 2.

## Anti-objetivos

- Instalar nada sin huella comprobada cuando la entrada pide `requireSha256`.
- Abrir el juego o el runner para probar. Todas las pruebas son automáticas con servidores locales falsos.

## Enfoques considerados

- **Elegido:** reutilizar el soporte de forge Gitea y espejos que ya tiene `RunnerSpec`, y añadir solo la
  lectura de `SHA256SUMS.txt` y un patrón de nombre de zip.
- Descartado: descargar desde el espejo `git.gtahub.st` como origen principal (es una copia de solo lectura; su
  palabra no verifica nada).
- Descartado: fijar a mano cada versión nueva en el catálogo (es lo que el usuario quiere dejar atrás).

## Huellas comprobadas (del `SHA256SUMS.txt` oficial de la v1.3.1, 2026-12-15)

| Archivo | SHA-256 |
|---|---|
| larp-v1.3.1-windows-FULL.zip | 646510d49837cad8b7efc6adb5b48a7e1abcad36da95a07bee05cde66e6dd7a8 |
| larp.exe (NVIDIA) | 8e0461e4868939d031b71e47aa9490d1a5b1c22535f41941280db9664ea2da96 |
| larp-v1.3.1-amd-windows-amd-FULL.zip | cc0a6fc2a5e7551d432a38a36b60c4f24f2aca9f9630ce2b7064aab55f50fa50 |
| larp.exe (AMD) | a50d13ed91163236030e2c72ccb65831ed09431790933973930877d6afb95b96 |
| larp-v1.3.1-arc-windows-arc-FULL.zip | 165a771190c5693ceb1f7d63743f861cf1ee8e04ffa4935ebc94bc4f14e17e2b |
| larp.exe (Intel Arc) | 26d887c986b60bec49e82927c2afb868598262f0e07a77c381a0245fc2275969 |
| vodka-win64.zip v0.7.5 (digest de GitHub) | 7470b853d01d175240aa90221274b3f174489d6c28a905cfe10da053b3536607 |

Los tres zips de larp guardan todo en `Larp\`, con el programa en `Larp\bin\larp.exe`, igual que la v1.2.x.
