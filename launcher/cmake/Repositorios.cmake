# XSEmu Reloaded: los repositorios de GitHub de los que el lanzador saca sus actualizaciones.
# ÚNICO SITIO que hay que cambiar al publicar el proyecto (ver README.md, «Publicar en GitHub»).
#
# MARCADOR: sustituye OWNER por tu usuario u organización de GitHub. Mientras empiece por "OWNER/", el
# lanzador lo trata como «sin repositorio»: no pregunta a nadie y Ajustes > Actualizaciones lo dice.
#
#   XSEMU_DEFAULT_UPDATE_REPOSITORY   releases del lanzador (xsemu-manifest.json + XSEmuReloaded-windows.zip)
#                                     y su runners/catalog.json
#   XSEMU_DEFAULT_MODMENU_REPOSITORY  opcional: releases de las que actualizar aparte el mod menu incluido
#                                     (alicuecanov6-manifest.json + AlicuecanoV6-<versión>.zip). Vacío: el
#                                     menú llega con el lanzador (mods/AlicuecanoV6) y no se pregunta a nadie
#
# Se pueden sobrescribir al configurar: -DXSEMU_UPDATE_REPOSITORY=yo/otro -DXSEMU_MODMENU_REPOSITORY=yo/otro
set(XSEMU_DEFAULT_UPDATE_REPOSITORY "deriva1945-ui/XSEmu-Reloaded-")
set(XSEMU_DEFAULT_MODMENU_REPOSITORY "")
