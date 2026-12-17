# Registro de cambios de XSEmu Reloaded

Las versiones del lanzador siguen `MAYOR.MENOR.PARCHE` (etiquetas `vX.Y.Z`; con sufijo, pre-release).
El detalle de todo lo que cambia respecto a XSEmu está en [docs/reloaded/CAMBIOS.md](docs/reloaded/CAMBIOS.md).
El mod menu AlicuecanoV6 lleva su propio registro en su paquete (`mods/AlicuecanoV6`).

## Sin publicar

- **larp desde su servidor nuevo**: LarpCity publica ahora en `git.larpcity.xyz` (v1.3.1). El lanzador
  instala y actualiza desde ahí y comprueba cada zip con el `SHA256SUMS.txt` de la versión; si no puede
  verificarlo, esa versión no se ofrece.
- **Runner nuevo: larp para Intel Arc** (tarjetas de la serie B). larp AMD ya no figura como versión de
  prueba.
- **VODKA sube a la v0.7.5**.
- **Instalar pone la última versión estable verificada**, no la fija del catálogo (salvo VODKA, que se
  queda en su versión fijada); una versión de prueba nunca se instala por defecto. Sin conexión, tras unos segundos se instala la versión fijada.
- **Mod menu con VODKA e Intel Arc**: ahora también se ofrece con VODKA y con larp para Intel Arc.
  Sin probar con esos runners todavía.
- **El mod menu con VODKA o con Intel Arc pide su propio sí**: activarlo para los juegos no basta; marca
  «Usar también con…» junto al menú en Mods. Sin ese sí, el juego arranca sin el menú.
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
