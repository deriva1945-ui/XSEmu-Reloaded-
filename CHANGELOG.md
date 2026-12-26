# Registro de cambios de XSEmu Reloaded

Las versiones del lanzador siguen `MAYOR.MENOR.PARCHE` (etiquetas `vX.Y.Z`; con sufijo, pre-release).
El detalle de todo lo que cambia respecto a XSEmu está en [docs/reloaded/CAMBIOS.md](docs/reloaded/CAMBIOS.md).
El mod menu AlicuecanoV6 lleva su propio registro en su paquete (`mods/AlicuecanoV6`).

## Sin publicar

- **El lanzador vuelve a compilar en Linux**: el mando usaba una convención de llamada que solo existe en Windows; corregido junto a otros avisos que GCC trata como error.
- **Compilaciones en GitHub**: cuando una falla, sus errores salen como anotaciones del flujo, que se leen sin iniciar sesión (`scripts/build_report.sh`).

## 1.2.0 (26 de diciembre de 2026)

Notas para el jugador: [docs/releases/v1.2.0.md](docs/releases/v1.2.0.md).

- **Vodka Continued 1.0.2, nuevo runner** (de XSEmu): la continuación de VODKA que hace ClemEsBot1, para NVIDIA RTX, con sus versiones anteriores, detección de instalaciones, partidas y textos en los 13 idiomas. No sustituye al recomendado.
- **«Abrir la página de incidencias» vuelve a funcionar**: el informe para LarpCity abría su página de GitHub, que ya no existe; ahora abre la de su servidor.
- **README rehecho**: más corto, con los runners y versiones de ahora, el mod menu 1.5.0 y capturas.
- **Código fuente del mod menu, completo**: el repositorio y cada versión publicada llevan el del menú 1.5.0 y el de ScriptHook VI con los cambios propios que usa (antes se citaba un fork que no estaba publicado).
- **La lista de «Versiones» ya no sale aplastada**: cuando las versiones llegaban con la ventana abierta, las filas se montaban unas sobre otras. Ahora cada una ocupa su sitio y la lista se desplaza.
- **Licencias de terceros del menú F10 traducido** (solo compilaciones propias): cada paquete lleva en `licenses` las de sus componentes, el código adaptado y las librerías de Rust.
- **Mod menu 1.5.0**: transformarse ya no da saltos (un cuerpo se funde en el otro) y, al volver, tu protagonista no se queda bloqueado ni enterrado. Lo que eliges durante un cambio se hace al acabar.
- **Mod menu 1.4.0**: al cargar o reiniciar empiezas con tu protagonista principal (o con quien elijas), animales que comparten dinero e inventario contigo e intentan sacar armas y subir a vehículos, buscador y aspecto nuevos. También eliges cuánto efectivo o cuánto dinero en BuckMe quieres tener y se queda en esa cantidad exacta; al transformarte, el personaje nuevo lleva el dinero, las armas y la munición de tu protagonista, y al volver conservas lo ganado y lo gastado.
- **VODKA, conectado otra vez, en la v0.9.2**: GitHub cerró su repositorio por una reclamación (HTTP 451) y el 25-12-2026 su autor retiró todas sus descargas, así que se instala desde la copia de la v0.9.2 que conserva el espejo de la comunidad. Si esa copia desaparece, no se podrá instalar de nuevo; la que ya tengas sigue funcionando. Solo se instala la versión fijada, comprobada con su SHA-256. Novedades: DualSense completo también por Bluetooth, preset aparte para DLSS Ray Reconstruction, botones reasignables, generación de fotogramas INT8, sin bandas negras, sonido más estable, 120 fps y los ajustes nuevos del F10. Al pasar de la v0.7.6 o anterior, los shaders se traducen de nuevo una vez; de la v0.7.7 en adelante se conservan.
- **VODKA · AMD (vodka-rdna)**, nuevo en la lista: la variante de VODKA para tarjetas AMD Radeon, fijada a la v1.4.2, con sus propios archivos y ajustes. Las instalaciones que ya tengas se reconocen como lo que son, y sus partidas se pueden importar.
- **Menú F10 de VODKA y VODKA · AMD en tu idioma**: opción «Menú F10 traducido» en la ficha de cada uno, apagada de serie. Juega con una compilación no oficial de la misma versión (v0.9.2 y v1.4.2) cuyo único cambio son los textos del F10, el medidor y los avisos, en los 13 idiomas del lanzador. Se coloca al lado del programa original, que no se toca y vuelve a usarse al apagarla o si tienes otra versión instalada. Va con su licencia GPL-3.0 y su código completo. **La versión publicada en GitHub no lleva esos programas**, así que no enseña la opción; es para compilaciones propias (`XSEMU_F10_DIR`).
- **Todas las versiones de cada runner**: «Versiones» muestra la lista completa, con buscador, notas, tamaño y fecha; se puede volver a una anterior. Las que no se pueden comprobar o ya no tienen archivo salen marcadas.
- **Los atajos de cada runner, traducidos**: la explicación de F9, F10 y F11 en la ficha del runner salía siempre en inglés.
- **Repaso de comodidad y estética**: más de 160 textos que salían siempre en inglés ya se traducen (pasos de instalación, opciones como «Predeterminado» o «Apagado», avisos) y las frases compuestas no pierden el espacio («y Signal…»). La página Runners dice qué hacer cuando no hay ninguno instalado, y Partidas enseña una sola tarjeta en ese caso. En los ajustes del juego los nombres aprovechan el ancho y «Restablecer» cabe en todos los idiomas. Los pasos del primer inicio se desplazan si no caben, en lugar de cortar las líneas de «Este PC».
- **Una lista de runners antigua ya no tapa a la del lanzador**: el catálogo lleva un número de revisión (`revision`), y si la lista publicada en GitHub es anterior a la incorporada, se queda la incorporada. Antes, una versión más nueva que lo publicado volvía a la lista vieja nada más abrirse.
- **Lo nuevo del XSEmu original hasta el 24-12-2026** (v0.7.9 y los cambios posteriores): el estado «retirado» del catálogo (`withdrawn`, con su esquema y comprobaciones), y un paquete de larp-more-better ya no se toma por larp al buscar instalaciones. El resto de esa versión son versiones fijadas y ajustes de runners que Reloaded no lleva.
- **Sin difuminado y con una sola estética**: el arte de la portada y del banner se ve nítido, con la trama de celdas en lugar del desenfoque; todas las tarjetas comparten fondo, esquinas y títulos con su tira roja.
- **Ajustes más claros**: cada fila dice si está «Cambiado» o «Como viene», se puede devolver a su valor, y una nota cuenta las avanzadas ocultas y las muestra. La búsqueda encuentra y abre las filas también en los idiomas que no son inglés.
- **Partidas por pestañas**: Ahora, Copias, Exportar e importar y Dónde están. Al importar, cada ranura distinta se pregunta por separado, con la más reciente marcada, y se avisa si falta espacio en el disco. «Aún no hay copias» ya no sale cuando sí las hay.
- **Traducciones**: las frases que se quedaban en inglés (recomendación de runner, fechas antiguas) ya salen en el idioma elegido; los 13 idiomas están completos.
- **Ajustes del juego caben otra vez en la ventana más pequeña**: el título de cada categoría pasa a Bahnschrift 18, el de las tarjetas de la maqueta; con el de 28 de las páginas, «Rendimiento» y su «8 cambiados» empujaban la tarjeta y «Solo cambiados» se salía 18 px por la derecha a 960x600. Las pruebas de la rejilla y del carril esperan a que el diseño se asiente y dejan la biblioteca en lista al terminar.
- **Runners con el acabado de la maqueta (Trama + Carril)**: cada runner sigue en una línea, ahora con su emblema en celdas (el nombre en dos tonos sobre #101010, esquinas de 4 px), «Principal» como chip con borde rojo y «Recomendado para tu GPU» en verde suave. La GPU pasa a la línea bajo el título («… Tu GPU: X.») y los botones de la cabecera bajan de línea en vez de cortarse (antes se leía «Buscar instalaciones e» a 1280 px). El nombre conserva todo su ancho: en ventanas estrechas ceden antes el resto de chips. De paso, el carril «Antes de jugar» actualiza sus nodos en vez de rehacerlos y la lista de la biblioteca recoloca las filas nuevas al cambiar de idioma. Nueva prueba en `tst_runnerspage`: cabecera y tiras sin solapes a 712 y 1032 px en en, de, ru, fr y es.
- **Ajustes con el acabado de la maqueta (Trama + Carril)**: la navegación es un carril, una línea de 2 px con un cuadrado por sección (el elegido, rojo dentro de su anillo rojo), con los grupos encima y desplazable si no cabe, así que «Mostrar avanzadas» y el pie ya no se pisan con las secciones. Cada grupo es una tarjeta de esquinas de 8 px con el título en Bahnschrift 18 y la tira roja de celdas; las filas miden al menos 60 px con el título en negrita, y los desplegables 34 px con esquinas de 4 px. Una fila estrecha (ruso a 960×600, la clave de SteamGridDB) pasa sus controles debajo del texto en vez de cortarlo. Sin cambios en grupos, búsqueda ni ajustes. `tst_settingspage` comprueba carril, tarjetas y filas a 960×600 en en, de, ru y fr.
- **Ficha del juego con el acabado de la maqueta (Trama + Carril)**: el título va en Bahnschrift 36 (28 si el nombre no cabe), «Antes de jugar» pasa a Bahnschrift 16 con la tira roja de celdas debajo, y un juego sin arte lleva en la banda el sol de celdas en los dos tonos de su portada, tenue y fundido hacia el título. El carril, Se ejecuta con y la página de VODKA no cambian. `tst_runnerspage` comprueba que título, tira y carril van uno debajo de otro en todos los tamaños e idiomas.
- **Biblioteca en lista con ficha (Trama + Carril)**: la biblioteca abre en la vista principal de la maqueta, una lista de juegos (portada en celdas, nombre, cinco celdas que resumen el carril y una palabra: Listo, Casi listo, Aún sin shaders…) con la ficha del elegido al lado: banda de arte en trama, título en Bahnschrift 36, «Antes de jugar» con su tira de celdas, el carril de cinco nodos y Jugar/Detalles. Un conmutador Lista/Rejilla en la cabecera cambia a la rejilla de siempre y se guarda en los ajustes (`library/view`). Doble clic o Intro en una fila juega; los nodos del carril llevan a Runners, Precalentamiento, Partidas o Mods. Estrecha, la lista se queda en portadas. De paso, los interruptores (46×24, pomo de celdas), los controles segmentados (segmento elegido con fila de celdas rojas), la columna roja de celdas del elemento activo de la barra lateral, el borde #242424 y los títulos de página en Bahnschrift 28 siguen la maqueta. `tst_runnerspage` comprueba que filas, ficha, carril y botones no se pisan a 960×600, 1000×700 y 1280×900 en en, de, ru y fr.
- **Biblioteca con el acabado de la maqueta (Trama + Carril)**: las portadas pasan a esquinas de 6 px (el anillo de selección las sigue con su aire de 2 px) y la separación de la rejilla a 20 px. La prueba de `tst_runnerspage` comprueba que ninguna portada se toca en 960×600 en alemán y ruso.
- **Carril «Antes de jugar» completo (Trama + Carril)**: la ficha del juego añade a Runner y Shaders los nodos Mando (el pad que ve XInput), Partidas (cuándo se hizo la última copia, del historial de la página Partidas) y Mods (cuántos hay activos, con el mod menu si está encendido), más la nota ámbar «Ya puedes jugar…» con «Precalentar ahora» cuando faltan shaders. Cada nodo se pulsa (o con Intro/Espacio) y lleva a su página: Runner y Mando a Runners, Shaders al precalentado, Partidas a Partidas con ese juego elegido, Mods a Mods. Prueba ampliada en `tst_runnerspage`: estados, pulsaciones y que nada se pisa en 960×600 ni en alemán, ruso y francés.
- **Discord: «Jugando a <juego>» junto al nombre (bloque 9)**: la actividad lleva ahora `type: 0` y `status_display_type` (2: el título del juego; 0: solo el nombre de la aplicación). Nuevo ajuste en Avanzado, «Texto junto a tu nombre» (`play/discordStatusText`, por defecto «Título del juego»). Si Discord contesta `ERROR` a la actividad, se reenvía una sola vez la forma clásica de antes y se anota en el registro. Sigue **apagado por defecto**, con la oferta de una sola vez; no cambia nada de lo que se envía fuera salvo esos dos campos, y solo va a la tubería local de Discord. Nunca probado con un Discord real: la prueba final es manual.
- **Anclaje de Windows 11 (bloque 7)**: la ventana del lanzador sigue sin marco a la vista, pero Windows ya la trata como una ventana normal: arrastrar la barra al borde superior la maximiza, a los lados la ancla (con Snap Assist), Win+Z y Win+flechas funcionan, pasar el ratón por el botón de maximizar abre el menú de diseños, y Alt+Espacio abre el menú del sistema. Se añaden la sombra y las esquinas redondeadas de Windows 11. La barra de 32 px, los botones de 46 px y los bordes de redimensionado de 6 px no cambian. Maximizada ocupa el área de trabajo del monitor (deja 2 px junto a una barra de tareas oculta); el modo TV y F11 siguen a pantalla completa sin marco. Si la barra de título de la ventana queda fuera de toda pantalla (monitor desenchufado, cambio de resolución), la ventana vuelve sola a una pantalla visible. `XSEMU_NO_WINFRAME=1` devuelve la ventana de antes. Nuevo ayudante `shell/WinFrame` y prueba `tst_winframe` (33 comprobaciones sobre rectángulos, sin ventana ni juego).
- **Ajustes reordenados (bloque 6)**: la columna de Ajustes agrupa ahora las secciones en Jugar, Biblioteca y partidas, Emulación, Conexión y privacidad, Apariencia y Lanzador, con un buscador (Ctrl+F; Esc lo vacía) que encuentra cualquier ajuste en el idioma activo y en inglés, y un interruptor «Mostrar avanzadas» (apagado por defecto, no se comparte). El modo básico oculta las filas avanzadas y las que XSEmu Core aún no puede hacer; el avanzado las muestra como antes. Se recuerda la última sección abierta por su id. Ninguna clave cambia de nombre; solo se añaden `ui/settingsAdvanced` y `ui/settingsSection`. Prueba nueva `tst_settingspage`: toda clave y toda fila de las páginas está en el índice (`core/SettingsIndex`).
- **Exportar e importar todas las partidas (bloque 5, parte 2)**: nuevo botón «Exportar todas las partidas…» en la página Partidas: un solo archivo `.xsemu-partidas` (un zip normal) con las partidas de todos los runners en su forma nativa y un `manifest.json` con tamaño y SHA-256 de cada archivo, sin rutas ni nombre del PC. Los ajustes del runner solo van si se marca, y siempre aparte, en `ajustes/`. «Importar partidas» abre estos archivos: se comprueba todo antes de usar nada (rutas, tamaños, hashes, archivos que sobran) y, si algo falla, no se importa nada. Antes de importar se copia al historial lo que hay («Antes de la importación»); si esa copia falla, no se importa. Los ajustes que trae un archivo nunca se aplican solos. Las partidas solo se leen y se copian: nunca se mueven ni se borran.
- **Partidas separadas de los ajustes (bloque 5, parte 1)**: al restaurar una copia, por defecto solo vuelven las partidas; los ajustes del runner de ese día (`settings.ini`, `menu_style.ini`) vuelven solo si se marca «Restaurar también los ajustes del runner de ese día». Antes de restaurar se copia siempre lo que hay, y las copias antiguas con ajustes siguen pudiendo restaurarlo todo.
- **Importación y copias rápidas (bloque 4)**: la caché de shaders que se trae de XSEmu se copia con la copia del sistema, varios archivos a la vez (4, con prioridad de disco baja), comprobada por tamaño y fecha; las partidas y los ajustes siguen leyéndose de vuelta y comparándose del todo. La fecha de modificación ahora sí se conserva (antes se perdía), así que reimportar salta lo idéntico. Reemplazar un archivo es una sola operación (nunca queda sin archivo). El progreso llega a la interfaz cada ~100 ms, no por archivo. Al mover un runner de unidad, `data` se compara por contenido y la carpeta `data` antigua no se borra: queda como `data (copia antes de mover)`.

- **Copia de la caché de VODKA al cruzar de época (parte 3)**: antes de pasar a una versión que reconstruye la caché de shaders, se copia la caché a la carpeta de datos del launcher (en segundo plano, con progreso, comprobada archivo a archivo, con espacio libre comprobado antes); se conservan las dos últimas copias. Si la copia falla, no se cambia de versión y la caché no se toca.
- **Página de ajustes de VODKA (parte 2)**: en los ajustes de un juego con VODKA salen las claves de su `settings.ini` que él mismo describe (solo las de imagen llevan nombre; el resto va en una sección plegada «Experimental», sin descripciones). Cada cambio se escribe al archivo al momento, como su menú F10; si el archivo cambia por fuera, la página lo relee. Si el archivo no existe no se crea.
- **VODKA a fondo (parte 1)**: el límite de FPS de VODKA vive en su `settings.ini` (`frame_rate`), igual que en larp:
  lo que cambias en el lanzador o en el F10 se ve en los dos sitios y ya no lo pisa una variable de entorno. Antes
  de cambiar de versión se copian `settings.ini` y `bindings.ini` (se guardan las 5 últimas). Al elegir otra
  versión, el diálogo dice si la caché de sombreadores sirve o se recompila. Una versión distinta de la fijada solo
  se instala si su lista de runtimes (`scripts/get-runtimes.ps1`) es idéntica a la de la fijada. Nuevo
  `scripts/gen_vodka_versions.py` (`runners/vodka-versions.json`, sin descargar nada).
- **larp AMD ya se lee en la lista de runners**: la tira de cada runner recortaba el nombre hasta dejar las tres
  versiones de larp idénticas; ahora la tira cede antes sus etiquetas que el nombre, y todo runner del catálogo
  tiene siempre su tarjeta visible e instalable.
- **Poner como principal**: cada runner instalado puede ser el principal; va primero en la lista, lo usa Jugar
  en los juegos sin elección propia, se guarda en los ajustes, solo hay uno y se puede quitar.
- **Estética «Trama + Carril»**: títulos en Bahnschrift, esquinas de 4 px y, en la ficha del juego, el carril
  «Antes de jugar» con Runner y Shaders como nodos sobre una línea de celdas.
- **Textos nuevos traducidos** a los 13 idiomas.
- **larp desde su servidor nuevo**: LarpCity publica ahora en `git.larpcity.xyz` (v1.3.1). El lanzador
  instala y actualiza desde ahí y comprueba cada zip con el `SHA256SUMS.txt` de la versión; si no puede
  verificarlo, esa versión no se ofrece.
- **Runner nuevo: larp para Intel Arc** (tarjetas de la serie B). larp AMD ya no figura como versión de
  prueba.
- **VODKA sube a la v0.7.6**.
- **Instalar pone la última versión estable verificada**, no la fija del catálogo (salvo VODKA, que se
  queda en su versión fijada); una versión de prueba nunca se instala por defecto. Sin conexión, tras unos segundos se instala la versión fijada.
- **Mod menu con VODKA**: funciona igual que con larp, comprobado por el jugador. Va activado de serie y
  solo depende del interruptor general del menú: sin aviso ni sí propio. Si habías marcado «Usar también
  con VODKA», ese valor se ignora.
- **Mod menu 1.1.0, rediseñado**: una banda a pantalla completa con pestañas y tres columnas, con el mismo
  aspecto que el launcher; letra más grande y con fondo sólido, sin textos que se pisen en ningún idioma.
  Armas y vehículos siguen como lista de nombres con la foto del que tengas seleccionado. Al cambiar de
  personaje sale una tarjeta de espera con el progreso.
- **Mod menu 1.0.1**: hace un solo cambio de personaje a la vez («Espera a que termine el cambio») y
  rechaza el cambio si el juego no tiene sitio para él, en vez de cerrarse. Tras cambiar de protagonista
  te deja donde estabas y no en su casa.
- **Mod menu con larp para Intel Arc**: también se ofrece, pero sin probar con ese runner todavía: pide su
  propio sí. Activarlo para los juegos no basta; marca «Usar también con…» junto al menú en Mods. Sin ese
  sí, el juego arranca sin el menú.
- **La revisión del PC reconoce Intel Arc**: recomienda larp para Intel Arc en la serie B y avisa de que
  las tarjetas de la serie A no sirven.
- **Opciones nuevas de VODKA v0.7.5**: idioma del juego, tearing, cola de cómputo asíncrono, VSync,
  ocultar la barra de compilación, arreglos del clima y de la lluvia y mandos de PlayStation por SDL,
  cada una con su valor por defecto como en el launcher de VODKA.
- **Instalar va más rápido** y, si a un runner le faltan sus runtimes, la página Runners ofrece
  «Reparar».
- **Runners en una línea**: cada runner ocupa una fila que se despliega para ver sus detalles, con
  «Desplegar todo» / «Plegar todo». Las listas se desplazan también con el dedo en pantallas táctiles.
- **Ajustes del juego, en su propia página**: se abre desde los detalles del juego, por categorías, con
  búsqueda por nombre o variable de lanzamiento, «Solo cambiados» y «Restablecer todo». Las variables
  avanzadas esperan a «Mostrar avanzadas», y lo que también cambia el menú F10 lo dice. Al cambiar de
  runner, se avisa de qué ajustes se mantienen y cuáles quedan guardados para el anterior.
- **Partidas de vodka-rdna**: la detección las encuentra para importarlas (se copian, nunca se mueven).

Parte de este bloque viene de XSEmu upstream (v0.7.4–v0.7.8), portado cambio a cambio.

## 1.1.0 (11 de diciembre de 2026)

Notas para el jugador: [docs/releases/v1.1.0.md](docs/releases/v1.1.0.md).

- **Importar desde el XSEmu original, cosa por cosa**: horas de juego, ajustes de cada juego, partidas
  de cada runner, mods y caché. Nunca sobrescribe; cada guardado original se copia en su propio `.zip`
  con fecha y hora.
- **Copias de partidas rehechas**: un `.zip` por copia (`<juego> - aaaa-mm-dd hh-mm.zip`), comprobadas
  con SHA-256 al crearlas y al restaurarlas, con número configurable y la última siempre conservada.
- **Runner nuevo: VODKA v0.5.4** de skuza (fork de larp para NVIDIA), ofrecido solo con tarjeta NVIDIA
  y tras aceptar sus términos.
- **larp**: generación de fotogramas, generador (DLSS o FSR) y NVIDIA Reflex se eligen desde el
  lanzador; el perfil del driver NVIDIA sube a 2048 MiB de memoria para sombreadores.
- **Arreglo**: el paquete de la versión se genera bien; los textos del mod menu conservaban otros
  finales de línea y sus huellas no coincidían con `paquete.json`.

Cambios anteriores que entran en esta primera versión publicada:

- Fusionado XSEmu v0.7.3 (incluye el runner jaxe en el catálogo de upstream) y equilibrado el perfil de
  Series X.
- El mod menu AlicuecanoV6 viene **desactivado** en una instalación nueva; se activa por juego en
  **Mods**. Una instalación que ya lo usaba lo mantiene activado.
- El mod menu se distribuye con el lanzador (`mods/AlicuecanoV6`, sin imágenes de terceros, con su código
  fuente en `mods/fuentes`). Puede actualizarse **por separado** si se configura un repositorio de
  releases (Ajustes → Actualizaciones): zip con SHA-256, cada archivo comprobado, cambio atómico con copia de la versión
  anterior y vuelta atrás si algo falla.
- La búsqueda automática de actualizaciones viene **desactivada** por defecto y espera mientras la red está
  en modo sin conexión; «Comprobar ahora» sigue preguntando cuando lo pulsas.
- Los repositorios de actualización se configuran en un único sitio: `launcher/cmake/Repositorios.cmake`.
- Discord: SET_ACTIVITY con la misma forma que discord-rpc.
