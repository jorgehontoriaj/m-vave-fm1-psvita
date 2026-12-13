# Colaborar

¡Gracias por tu interés! Informes de fallos en una Vita real, firmwares nuevos y mejoras son bienvenidos.

## Informar de un fallo

Usa la plantilla de *issue* y adjunta `ux0:data/fm1vita/trace.txt` y una foto de la pantalla
([docs/troubleshooting.md](docs/troubleshooting.md)).

## Cambios en el código

1. Prepara el entorno: `scripts/setup-toolchain.sh` y `scripts/fetch-firmwares.sh` ([docs/building.md](docs/building.md)).
2. Haz tu cambio en una rama.
3. Comprueba que pasan las pruebas:

   ```sh
   ./build.sh vita
   ./build.sh plugins
   CORES="lunar quod halflight midnight untrue voicemail worntape tone diag felucca x0x tribe skiff maku" ./build.sh host
   mkdir -p out && build/host/host_test out 60
   ./build.sh armtest && qemu-arm -cpu cortex-a9 build/armtest/arm_test
   ```

4. Si cambias algo visible para el usuario, añádelo a `CHANGELOG.md` en una sección «Sin publicar».
5. Abre un *pull request* explicando qué cambia y cómo lo has probado (¿en una Vita real?).

## Estilo

- C99 (`gnu99`), 4 espacios, líneas de hasta ~120 columnas.
- Cada archivo empieza con `SPDX-License-Identifier`.
- Comentarios en inglés; documentación de usuario en español.
- El código de la app no depende de ningún firmware: lo propio de cada uno va en su adaptador (`cores/<id>/`).

## Firmwares nuevos

Sigue [docs/porting.md](docs/porting.md). Antes de proponer uno, comprueba su licencia: los MIT y compatibles pueden
ir integrados; los GPL, como plugin. Añade el repositorio y el commit a `firmwares.lock`, y sus avisos a
`licenses/NOTICE.md` o a `scripts/package-release.sh`.

## Licencia

Al contribuir aceptas que tu código se publique bajo la licencia MIT del proyecto.
