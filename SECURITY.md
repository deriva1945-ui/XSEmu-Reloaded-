# Seguridad

## Versiones con soporte

Solo la última versión publicada en **Releases** recibe arreglos de seguridad.

## Cómo avisar de un problema

**No abras un issue público.** Usa el aviso privado de GitHub: pestaña **Security** → **Report a
vulnerability** de este repositorio. Cuenta qué pasa, cómo reproducirlo y qué versión usas.

Este proyecto lo lleva una sola persona a su ritmo: contestaré en cuanto pueda y te diré qué voy a
hacer. Cuando haya arreglo, se publicará una versión nueva y, si quieres, se te mencionará.

## Qué entra

- El lanzador (`launcher/`), sus scripts y su forma de descargar y comprobar archivos (SHA-256, firmas,
  actualizaciones).
- El paquete del mod menu que se distribuye con él (`mods/AlicuecanoV6`).

Los fallos del runner larp van a [LarpCity](https://github.com/larpcity/larp); los del XSEmu original,
a [XSEmu](https://github.com/zortos293/XSEmu).

Recuerda que los runners ejecutan código del juego en tu PC y no son un entorno aislado: eso no es un
fallo del lanzador.

---

**English:** please do not open a public issue. Use GitHub's private reporting (**Security** →
**Report a vulnerability**). This is a one-person project; I will answer as soon as I can.
