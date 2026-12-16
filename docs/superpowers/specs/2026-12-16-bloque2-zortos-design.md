# Bloque 2: lo nuevo de XSEmu v0.7.4–v0.7.8 en XSEmu Reloaded — diseño

> **✅ APROBADO POR EL USUARIO (2026-12-16).** Lo escribí de noche, con permiso para trabajar solo; el
> usuario revisó las 9 decisiones marcadas con **[decisión mía]** y las dio por buenas tal cual.

## Para qué

El usuario pidió: «zzortos a sacado versiones nuevas de XSEMU revisas e integralas con esta nueva
update». Entre v0.7.3 (la última que fusionamos) y v0.7.8, upstream hizo 19 commits:
- 7 funcionales, con 15 cambios distintos;
- 6 que solo suben pins de runners que no ofrecemos;
- 5 de notas de versión;
- 1 que ya tenemos.

El análisis completo, con commits y líneas, está en `.superpowers/sdd/bloque2-zortos-notes.md`.

## Objetivos

- Traer lo que mejora al jugador sin perder la identidad de Reloaded:
  - VODKA v0.7.5 completo;
  - instalación más robusta;
  - página de ajustes del juego con categorías y búsqueda;
  - desplazamiento táctil;
  - runners en una línea.
- Todo en español y traducido a los 13 idiomas, sin textos en inglés sueltos.
- Los tests de upstream entran casi sin cambios, porque actualizamos su catálogo de prueba
  (`scripts/test_data/upstream_catalog.json`).

## No-objetivos

- No hacer `git merge v0.7.8`: las bases son distintas (a054270a ≠ 78213461) y chocaría todo el
  catálogo. Se porta commit a commit.
- No copiar los pins de los runners de upstream que no ofrecemos.
- No copiar sus notas de versión.

## Anti-objetivos (lo que lo haría un fracaso aunque funcione)

- Que el jugador vea textos en inglés o etiquetas rotas en español. Por ejemplo, upstream lee con
  una regex el texto inglés «Default (…)», que en español falla.
- Perder lo nuestro de la tarjeta de ajustes por juego: la marca del menú F10, las variables
  avanzadas, las notas de riesgo, la consola fijada y el preset de Series X.
- Pedir otra vez la aceptación de términos por un cambio de redacción.

## Enfoques considerados

1. **Fusionar v0.7.8 entera.** Descartado: reaplicaría 3166 commits por la base distinta.
2. **Portar solo los datos (catálogo de VODKA) y no la interfaz.** Barato, pero deja fuera la página
   de ajustes con búsqueda, que encaja con el bloque 6 (reajuste de ajustes) que el usuario pidió.
3. **Portar por piezas, en el orden de menor a mayor riesgo, adaptando cada una a lo nuestro.**
   **Elegido [decisión mía]:** cada pieza se prueba y revisa sola, y la más cara (la página de
   ajustes) va al final, cuando el resto ya está estable.

## Piezas, en orden

| # | Pieza | Qué ve el jugador |
|---|---|---|
| T1 | Catálogo de prueba v0.7.8. Código de `category`, `supersededVersions`, `fetchLists`, el parser de Darner y `pin_runners.py`. | Nada; es la base de lo demás. |
| T2 | Instalación robusta. Cada archivo se hashea una sola vez y la interfaz no se congela. `lacksFetchedFile` vuelve a ofrecer el pin si falta una descarga. | Instalar VODKA tarda menos. Quien instaló VODKA v0.7.5 sin sus runtimes ve «Reparar». |
| T3 | VODKA v0.7.5 completo: 5 opciones, 3 ajustes, nuevas resoluciones y 20 FPS, `clearEnvironment`, `fileSha256` y `fetchLists`. Además, `category` en las 63 filas de nuestros 4 runners. | Más opciones de VODKA, traducidas. |
| T4 | Desplazamiento táctil y barras de 16 px. | Las listas se arrastran con el dedo o el ratón, como en el móvil. |
| T5 | Runners en una línea: chevron, estado, versión, acción y «Desplegar/Plegar todo». | Página de runners más limpia. |
| T6 | Página de ajustes del juego con categorías y búsqueda, adaptada a lo nuestro. | Los ajustes del juego, ordenados y con buscador. |
| T7 | Opcional: rutas de partidas de vodka-rdna en la detección, solo para importar partidas. | Se importan partidas de quien venga de ese runner. |

Requisito: el bloque 1 (`bloque1-runners`) cerrado. T2 toca el mismo `RunnerManager::status()`
que su tarea 4.

## Decisiones sobre lo que ve el jugador [todas mías, a revisar]

1. **Tarjeta de ajustes por juego → página propia.**
   - Se sigue a upstream: la ficha del juego muestra un resumen («3 ajustes cambiados») y un
     botón «Ajustes del juego», que abre la página con categorías y búsqueda.
   - «Usar valores por defecto» pasa a «Restablecer todo», con confirmación.
   - Motivo: el usuario pidió un reajuste de los ajustes con búsqueda (bloque 6), y esto adelanta
     la mitad.
2. **Variables avanzadas.**
   - Las avanzadas quedan ocultas hasta marcar «Mostrar avanzadas», que es nuestro campo
     `advanced`.
   - No son una categoría más: van dentro de su categoría, con una marca.
   - Motivo: el usuario pidió básico/avanzado.
3. **Marca F10.**
   - Cada ajuste que se sincroniza con `settings.ini` lleva la nota «También se cambia en el menú
     F10».
   - El origen del valor se pasa como dato estructurado, nunca reparseando texto traducido.
   - En la columna de lanzamiento, esos ajustes dicen «settings.ini» en vez de la variable.
4. **«Ray tracing off» en VODKA.**
   - Se quita si el código de VODKA v0.7.5 ya no lee la variable. Hay que comprobarlo en su fuente
     al implementar T3.
   - La elección guardada se borra en silencio. Dejar una opción que no hace nada engaña.
5. **LARP_SHADER_REPLACE en VODKA.** Vino de upstream (de la entrada de larp, no lo pusimos
   nosotros) y upstream lo quitó de VODKA. Se quita igual.
6. **Barras de desplazamiento.** Usan los tokens de nuestra paleta (acento rojo), no colores
   fijos de upstream.
7. **Runners plegados.** Al abrir la página salen desplegados los instalados y el recomendado para
   la GPU detectada; el resto, plegado. La elección del jugador se recuerda (`runners/expanded`).
8. **vodka-rdna.**
   - No se añade como runner. Para AMD ya tenemos larp-amd de LarpCity, y otra fuente amplía lo que
     distribuimos.
   - Sí entran sus rutas de partidas (T7), para importar.
9. **Términos de VODKA y XeSS.**
   - Se conserva nuestro texto mientras la licencia no cambie de verdad. Solo cambió la nota
     (`note`), y un cambio de redacción no debe volver a pedir aceptación.
   - Si `termsKey` incluye la nota, no se copia.

## Restricciones

- Las de siempre:
  - en español;
  - nada de publicar ni hacer push hasta el OK;
  - nunca abrir el juego ni el lanzador;
  - compilar a prioridad baja;
  - nunca escribir el título del juego (barrido de redacción);
  - créditos y licencias intactos.
- El id `larp-amd` de upstream es otro runner (iceboerg00). Ni sus `supersededVersions` ni sus pins
  pueden llegar a nuestro catálogo real. Los tests con el catálogo de prueba sí lo usan.
- `category` es obligatoria solo en nuestro catálogo. Un runner personalizado sin ella cae en
  «Otros» y nunca se rechaza.
- Todos los textos nuevos pasan por `XT()` e `i18n_sync.py`. Las listas tipo «a, b y c» usan
  `QLocale::createSeparatedList`.

## Lo que queda al criterio de quien lo construya

- El reparto exacto de las 63 filas en categorías.
- Los nombres internos.
- Cómo se cuentan los hashes en el test de T2.
- Si T5 se integra en `RunnersPage` o en un widget de fila propio.

## Lo que necesito del usuario

Que revise las 9 decisiones de arriba, sobre todo la 1 (la tarjeta pasa a página) y la 7 (qué
runners salen desplegados).
