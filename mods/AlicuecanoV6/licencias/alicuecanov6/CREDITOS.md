# Créditos

AlicuecanoV6 menu es un rework, con código propio, del trainer de ejemplo de **ScriptHook VI**. Todo lo que
sigue es trabajo de otras personas: sin ello este menú no existiría.

## ScriptHook VI, de modpapi

- Proyecto: <https://github.com/modpapi/scripthook-vi>
- Licencia del código: GNU GPL versión 3 o posterior (`GPL-3.0-or-later`).
- De ahí vienen el núcleo que carga los mods en el juego (`shvi_core.dll`), el SDK con el que se compila este menú,
  la forma de crear personas, vehículos y objetos con las funciones de los scripts del juego, la búsqueda del dinero
  en memoria y las notas de qué funciona en GTA VI y qué no. El menú se escribió de nuevo, pero se basa en ese
  trabajo y en sus descubrimientos.
- El paquete del menú (`dist/AlicuecanoV6`) incluye `shvi_core.dll` y el cargador `xinput1_4.dll` de ScriptHook VI,
  compilados a partir de modpapi/scripthook-vi (base: commit `ef2041e4`) con cambios propios en el overlay y el SDK
  (imágenes en el menú). Al ser GPL-3.0, su código fuente con esos cambios se publica junto a cada release (ver
  `SHVI_REPO` en `.github/workflows/release.yml`).
- Como el trainer original es GPL-3, este menú también lo es (ver `LICENSE`). Si compartes el `.asi`, comparte
  también el código fuente de esta versión (o di dónde conseguirlo), con `LICENSE` y este archivo.

## NativeDB de ScriptHook VI

> GTA VI NativeDB from [ScriptHook VI](https://github.com/modpapi/scripthook-vi), licensed under
> [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

- Autores: los colaboradores de ScriptHook VI. Licencia [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/);
  la licencia solo cubre los datos de `nativedb/db/`, no el código.
- **Cambios:** no se modifica. El menú usa las cabeceras que genera el SDK (`natives_full.hpp`) y
  `herramientas/generar_datos.py` saca de sus tablas de nombres la lista de modelos, armas y vehículos que va
  dentro del menú (`src/av6/datos/juego.inc`), reordenada y con nombres en español.
- Según la propia NativeDB, parte de sus nombres tienen origen en otras fuentes, que también se agradecen:
  - [scout](https://github.com/voidstar0/scout) de voidstar0 (licencia MIT): nombres y firmas de unas 150 funciones.
  - Las NativeDB de GTA V y Red Dead Redemption 2 (formato y nombres candidatos), de la comunidad de alloc8or.
- Los nombres de modelos, armas y vehículos son textos del propio juego: son de Rockstar Games. La licencia solo
  cubre la selección y la correspondencia de hashes.

## ragetools / vi-data

- <https://github.com/ragetools/vi-data>
- Nombres de modelos de personas, animales y vehículos, armas y modificadores de color.

## Imágenes de coches y armas

- Fotos de [gta.wiki](https://gta.wiki) (264 coches y 49 armas), usadas solo como referencia al lado del menú. Sus
  derechos son de sus autores y de Rockstar Games; **no** están bajo la licencia GPL de este proyecto. Si eres
  autor de alguna y quieres que se quite, se quita.
- Fotos de la base de datos de **ViceCityHub** (<https://vicecityhub.eu/database>): 23 coches (`216cstreamer`,
  `bfinjection4`, `calder`, `cretacean`, `crusher`, `declasse500`, `devanity`, `duster2`, `fortune`, `furrowtc2350`,
  `gauntlet5`, `golfcarthotrod`, `hemming`, `kamacho`, `manana`, `outlaw`, `rhino`, `sedna`, `speeder700gt`,
  `stallion`, `tractor2`, `vamos`, `vitello`), 4 vehículos especiales (Brimstone Golfer, DriveShaft Hustler,
  Street Art Squalo y Twinstripe Vigero) y 144 armas (granada aturdidora, lanzacohetes Hauners H-AT, 20 armas
  añadidas en diciembre de 2026 y 122 armas especiales), recortadas
  a 2:1 y reducidas a 512x256. ViceCityHub es una web de fans no oficial; sus condiciones
  (<https://vicecityhub.eu/terms>, noviembre de 2026) no indican licencia de reutilización ni la prohíben. Sus
  derechos son de sus autores y de Rockstar Games; **no** están bajo la GPL. Si alguien quiere que se quiten, se quitan.
  Su lista de vehículos y armas no trae nombres internos (de modelo o hash), así que de ahí no se añadió ninguna
  entrada nueva al menú: solo fotos de lo que ya estaba.
- Los iconos de reserva (los archivos que empiezan por `_`) los dibuja `imagenes/generar_iconos.ps1`: son de
  este proyecto, GPL-3.0 como el resto.

## Lo que se ha averiguado del juego

- Algunas funciones (pasar el control a otra persona al transformarse, buscar los talleres del juego, la cola de
  `SET_PLAYER_MODEL`, el dinero) se localizaron analizando el ejecutable del juego con el desensamblador de
  ScriptHook VI, solo para que el mod funcione con él. El menú no incluye código ni archivos del juego: solo
  guarda unas pocas direcciones y comprueba los primeros bytes antes de usarlas.

## Para jugar

- El menú funciona dentro del emulador **XSEmu / Larp** y con el núcleo de ScriptHook VI (`shvi_core.dll`). Ninguno
  de los dos va incluido en este proyecto: cada uno tiene sus autores y su licencia.

## Grand Theft Auto VI

- GTA VI y todo lo que contiene es de Rockstar Games / Take-Two Interactive. Este menú no está hecho ni respaldado
  por ellos, y ninguna licencia de este proyecto da derechos sobre el juego ni sus archivos.

## Fuentes de la lista de idiomas

Los 13 idiomas del menú son los de la interfaz de GTA VI, según:

- Rockstar Games, idiomas de GTA V (los mismos que anuncia GTA VI): <https://support.rockstargames.com>
- GTABoom y GamerMarkt, listas de idiomas de texto de GTA VI.

Las traducciones del menú las hizo AlicuecanoV6. Cualquiera puede corregirlas en `idiomas/<código>.txt`.
