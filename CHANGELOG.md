# Registro de cambios de XSEmu Reloaded

Las versiones del lanzador siguen `MAYOR.MENOR.PARCHE` (etiquetas `vX.Y.Z`; con sufijo, pre-release).
El detalle de todo lo que cambia respecto a XSEmu está en [docs/reloaded/CAMBIOS.md](docs/reloaded/CAMBIOS.md).
El mod menu AlicuecanoV6 lleva su propio registro en su paquete (`mods/AlicuecanoV6`).

## Sin publicar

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
