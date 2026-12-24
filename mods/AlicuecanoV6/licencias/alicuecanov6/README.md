# AlicuecanoV6 menu

Menú de trucos para **GTA VI** (versión de Xbox 1.0.2.1, build 1794606036, en el emulador XSEmu / Larp), hecho
sobre [ScriptHook VI](https://github.com/modpapi/scripthook-vi) de modpapi. Es un rework con código propio de su
trainer de ejemplo: mismos cimientos, menú nuevo. Ver [CREDITOS.md](CREDITOS.md).

## Qué tiene

- **Jugador:** vida, modo dios, policía y estrellas, habilidades, movimiento, cambiar de protagonista.
- **Armas:** todas o por tipo, munición infinita, no perderlas al morir.
- **Dinero:** deja el efectivo o el saldo de BuckMe en la cantidad exacta que escribas.
- **Mi vehículo:** tuneo al máximo, nitro, velocímetro, se da la vuelta solo, traer tu último coche, luces,
  puertas y *Guardar en el garaje*.
- **Talleres del juego:** te lleva con el coche al taller de tuneo o al Pay 'n' Spray más cercano, que abren su
  menú original.
- **Garaje:** tus coches guardados con su tuneo, para sacarlos cuando quieras.
- **Crear vehículo**, **Crear personas y animales** y **Transformarse** (en animales que atacan, el botón de
  atacar muerde o embiste).
- **Siendo un animal** (dentro de Transformarse): tus armas con clic derecho e izquierdo, y F para subir y bajar de
  vehículos, que se conducen con W, S, A y D. Sin manos ni postura de conducir se ve raro a propósito.
- **Al cargar, empezar con** (Ajustes > Partida): Jason, Lucía o el de la partida.
- **Teletransporte**, **Hora y clima**, **Ciudad** y **Cámara y pantalla**.
- **Ajustes:** 13 idiomas, temas y color propio, tamaño, ancho, posición, filas, opacidad, imágenes y tecla para abrir.

Versión actual: la del archivo [`VERSION`](VERSION). Los cambios de cada versión están en [CHANGELOG.md](CHANGELOG.md).

## Instalar con XSEmu Reloaded (recomendado)

El lanzador **XSEmu Reloaded** trae el menú incluido, pero **desactivado**. Para usarlo:

1. Abre el lanzador, entra en **Mods** (o en la ficha del juego) y activa **AlicuecanoV6 (mod menu)** para GTA VI.
2. Pulsa **Jugar** con el runner larp. Cada partida pone el menú junto a `larp.exe` y al cerrar el juego se retira:
   las actualizaciones de larp nunca lo pierden. Tus ajustes, garaje y lugares se guardan en los datos del lanzador.

### Actualizar el menú

Las actualizaciones del menú van **por separado** de las del lanzador, desde las releases de este repositorio:

- En el lanzador, **Ajustes → Actualizaciones → Mod menu AlicuecanoV6 → Buscar actualización**. Solo se conecta
  cuando lo pides (no hay comprobación automática).
- Si hay una versión nueva, **Instalar** descarga el zip de la release, comprueba su SHA-256 y el de cada archivo,
  y sustituye el paquete de golpe guardando el anterior; si algo falla, deja el anterior como estaba.
  **Volver a la versión anterior** recupera la copia guardada.
- No se puede actualizar con el juego abierto.

## Instalar a mano

En la carpeta del emulador, `...\XSEmu\runners\larp\app\bin\shvi\`:

| Archivo | Dónde va |
| --- | --- |
| `shvi_core.dll` (de ScriptHook VI) | `shvi\` |
| `alicuecanov6.asi` | `shvi\plugins\` |
| `idiomas\*.txt` | `shvi\alicuecanov6\idiomas\` |
| `imagenes\coches`, `imagenes\armas` | `shvi\alicuecanov6\imagenes\` |

No dejes a la vez el `trainer.asi` original en `plugins\`: los dos se abren con F4.

## Usar

- **F4** abre y cierra el menú (se cambia en Ajustes > Teclas).
- Flechas o teclado numérico para moverte, **Intro** para elegir, **Retroceso** para volver.
- Si Retroceso también te saca del taller de tuneo del juego (larp lo usa como botón B), cambia la tecla para volver
  en Ajustes > Teclas > *Tecla para volver*. El **0 del teclado numérico** vuelve siempre.
- En los números con `$` puedes escribir con **0-9**; **Supr** borra la última cifra.
- Solo teclado y ratón: el menú no lee nunca el mando, así que no interfiere con él.
- **Re Pág / Av Pág** saltan una página, **Inicio / Fin** van al principio y al final de la lista.
- **Tab** abre la búsqueda en todo el menú: escribe (sin tildes ni mayúsculas) y salta a la primera opción que coincide;
  **↑ / ↓** pasan entre resultados, **Retroceso** borra una letra, **Intro** cierra la búsqueda.
- El menú recuerda por dónde ibas y se abre en el mismo sitio la próxima vez (`posicion` en `ajustes.ini`).

### Dinero

GTA VI no tiene ninguna función para dar dinero. El menú lee el efectivo en el inventario del jugador, igual que lo
hace el juego, y cambia esa cantidad. Antes comprueba que cuadra con lo que dice el juego, y si al final no cuadra, lo
deja todo como estaba. Escribe la cantidad en *Dejar el efectivo en* o *Dejar BuckMe en* y pulsa Intro: te quedas con
esa cantidad. Necesitas llevar algo de efectivo, aunque sea 1 $, y tener algo ingresado en BuckMe. Los ahorros de
BuckMe cuentan en la historia del juego. Si el efectivo no funciona, *Soltar una cartera con dinero* hace aparecer delante a alguien con el dinero; se
cae al suelo y lo recoges como en el juego.

## Personalizar

Todo está en `shvi\alicuecanov6\` y se edita con el Bloc de notas. Después, en el menú: Ajustes > Recargar archivos.

Si la variable de entorno `ALICUECANOV6_DATOS` nombra una carpeta (XSEmu Reloaded la pone), `ajustes.ini`,
`garaje.txt`, `lugares.txt` y `ordenes.txt` van ahí, fuera de larp, y sobreviven a sus actualizaciones. La primera
vez se copian ahí los de `shvi\alicuecanov6\`. `idiomas\` e `imagenes\` siguen en `shvi\alicuecanov6\`.

- `ajustes.ini`: idioma, tema, colores, tamaño, posición, tecla, título...
- `idiomas\<código>.txt`: una línea por texto, `texto en español = traducción`. Lo que falte sale en español.
- `garaje.txt`: tus coches guardados.
- `lugares.txt`: sitios para teletransportarte (`nombre;x;y;z`).
- `imagenes\`: fotos propias de coches y armas (ver `imagenes\LEEME.txt`). Las fotos por modelo
  (`coches\<nombre>.jpg`, `armas\<nombre>.jpg`) no van en el paquete: se buscan primero en `imagenes\` de la carpeta de
  datos (`ALICUECANOV6_DATOS`), luego en `shvi\imagenes\`, y solo si el modelo no tiene foto se usa el icono de su grupo.

## Compilar

Hace falta Visual Studio 2022 (C++) y la carpeta de `scripthook-vi` al lado de esta:

```
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

El mod sale en `build\shvi\plugins\alicuecanov6.asi`. Para el paquete que usa el lanzador:

```
powershell -ExecutionPolicy Bypass -File herramientas\empaquetar.ps1
```

Deja `dist\AlicuecanoV6\` (lo que copia el lanzador al compilarse), `dist\AlicuecanoV6-<versión>.zip` y
`dist\alicuecanov6-manifest.json` (versión, nombre del zip, tamaño y SHA-256).

## Publicar una versión

1. Sube el número de [`VERSION`](VERSION) (por ejemplo `1.0.1`) y anota los cambios en [CHANGELOG.md](CHANGELOG.md).
2. Haz commit y crea la etiqueta: `git tag v1.0.1` y `git push origin main --tags`.
3. El workflow `.github/workflows/release.yml` compila, pasa las pruebas, empaqueta y crea la release con el zip y
   `alicuecanov6-manifest.json`. Si prefieres hacerlo a mano, ejecuta `empaquetar.ps1` y sube esos dos archivos a
   una release cuya etiqueta sea `v` + la versión.

El lanzador solo ofrece releases que lleven `alicuecanov6-manifest.json` y cuya versión sea mayor que la instalada. Las traducciones se regeneran con
`python herramientas\traducciones.py`, a partir de `herramientas\textos.txt` (que saca `herramientas\textos.py`).

## Licencia

GNU GPL versión 3 o posterior, como ScriptHook VI. Ver [LICENSE](LICENSE) y [CREDITOS.md](CREDITOS.md).
Los datos de la NativeDB de ScriptHook VI que usa el menú son CC BY 4.0. Las fotos de `imagenes/` que no empiezan
por `_` son de gta.wiki y no están bajo la GPL. Si compartes el `.asi`, comparte también su código fuente.
GTA VI es de Rockstar Games; este proyecto no tiene relación con ellos.
