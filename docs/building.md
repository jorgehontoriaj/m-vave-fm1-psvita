# Compilar y probar

## Qué hace falta

FM-1 Vita no usa el VitaSDK completo. Usa el compilador `arm-none-eabi-gcc` del sistema, con newlib, y solo las
partes de VitaSDK que hacen falta para empaquetar: las herramientas de
[vita-toolchain](https://github.com/vitasdk/vita-toolchain), las cabeceras de
[vita-headers](https://github.com/vitasdk/vita-headers) y las bibliotecas *stub* de importación.

En Debian o Ubuntu (también en WSL):

```sh
sudo apt install build-essential cmake autoconf automake libtool pkg-config libyaml-dev libzip-dev zlib1g-dev git \
    gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib llvm \
    python3 python3-pil python3-fonttools python3-numpy python3-scipy \
    pngquant qemu-user zip
```

| Paquete | Para qué |
| --- | --- |
| `gcc-arm-none-eabi`, `libnewlib-…`, `libstdc++-…` | Compilar para el Cortex-A9 (Thumb-2, NEON, *float* por hardware) |
| `cmake`, `autoconf`, `libyaml-dev`, `libzip-dev`, `zlib1g-dev` | Compilar vita-toolchain y libelf |
| `llvm` | `llvm-mc` y `llvm-ar` para los *stubs*; `llvm-readelf` para una comprobación del enlace |
| `python3`, `python3-pil`, `python3-fonttools`, `python3-numpy`, `python3-scipy` | Generadores de los firmwares (fuentes, tablas, muestras) |
| `pngquant` | Solo para regenerar las imágenes de LiveArea (`tools/make_assets.py`) |
| `qemu-user` | Las pruebas ARM sin Vita |

## Preparar

```sh
scripts/setup-toolchain.sh      # deps/vita: libelf 0.8.13, vita-toolchain, vita-headers, stubs
scripts/fetch-firmwares.sh      # deps/firmwares: cada firmware en el commit de firmwares.lock
```

Las dos se pueden repetir: solo hacen lo que falta. Las versiones de las herramientas están fijadas dentro de
`scripts/setup-toolchain.sh`, y las de los firmwares en `firmwares.lock`.

Los generadores de los firmwares dibujan sus fuentes con Pillow y fontTools: con otras versiones de esas
bibliotecas los `.suprx` pueden salir con algún píxel distinto, sin otra diferencia.

`deps/` no se sube al repositorio. Para usar checkouts propios: `FIRMWARES=<carpeta>` y `VITA=<carpeta>`.

## Compilar

| Orden | Resultado |
| --- | --- |
| `./build.sh vita` | `build/vita/fm1vita.vpk`: la app con los firmwares integrados |
| `./build.sh plugins` | `build/plugins/out/*.suprx`, y una prueba en qemu de cada uno |
| `./build.sh host` | `build/host/host_test`: la prueba de escritorio |
| `./build.sh armtest` | `build/armtest/arm_test`: el código ARM de la app, para qemu |

Variables:

| Variable | Por defecto | Qué es |
| --- | --- | --- |
| `CORES` | `lunar quod halflight midnight untrue voicemail worntape tone diag` | Firmwares integrados, en el orden del menú |
| `PLUGINS` | `lunargpl felucca x0x tribe skiff maku` | Plugins que construye `./build.sh plugins` |
| `VERSION` | la de `build.sh` | Versión de la app (`APP_VER` del VPK) |
| `TITLE_ID` | `FMVT00001` | Identificador de la app en la Vita |
| `DEPS`, `FIRMWARES`, `VITA` | `deps`, `deps/firmwares`, `deps/vita` | Dónde están las dependencias |
| `J` | `2` | Trabajos en paralelo |

Ejemplo: `CORES="lunar tone" ./build.sh vita` hace un VPK con solo esos dos.

`./build.sh vita` comprueba después de enlazar que ningún salto Thumb vaya directamente a una función del sistema
(la causa del cierre C2-12828-1; ver [architecture.md](architecture.md)).

## Probar sin Vita

```sh
CORES="lunar quod halflight midnight untrue voicemail worntape tone diag felucca x0x tribe skiff maku" \
    ./build.sh host
mkdir -p out && build/host/host_test out 60      # WAV, capturas del panel y prueba de perillas

./build.sh armtest && qemu-arm -cpu cortex-a9 build/armtest/arm_test
./build.sh plugins                               # ya ejecuta build/plugins/<id>/plugin_test en qemu
```

| Prueba | Qué comprueba |
| --- | --- |
| `host_test` | Cada firmware suena, dibuja su pantalla, guarda y recupera su estado; las perillas en los dos sentidos (girar en el panel cambia el firmware; cambiar el firmware se ve en el panel). Deja un WAV y capturas `.ppm` de cada uno |
| `arm_test` | El mismo código ARM que el VPK en qemu: aritmética del runtime, alineación, cada firmware suena y su estado va y vuelve |
| `plugin_test` | El contrato de plugin: rechaza otra versión, arranca, suena, perillas, estado (también tras recargarlo) y parada |

Todas devuelven un código distinto de 0 si algo falla. La integración continua
(`.github/workflows/ci.yml`) las ejecuta en cada *push*.

## Publicar una versión

1. Sube `VERSION` en `build.sh` y anota los cambios en `CHANGELOG.md`.
2. `./build.sh vita && ./build.sh plugins`
3. `scripts/package-release.sh` deja en `dist/`:
   - `fm1vita-<versión>.vpk`;
   - `fm1vita-plugins-<versión>.zip`: los plugins, cómo instalarlos, sus licencias y avisos;
   - `fm1vita-plugins-src-<versión>.zip`: el código fuente completo y correspondiente de los plugins, que la
     GPL-3.0 obliga a ofrecer con los binarios;
   - `SHA256SUMS`.
4. Escribe las notas en `docs/releases/v<versión>.md` y sube una etiqueta `v<versión>` (por ejemplo `v02.20`). El flujo
   `.github/workflows/release.yml` compila, empaqueta y publica la *release* con esos cuatro archivos y esas notas.
