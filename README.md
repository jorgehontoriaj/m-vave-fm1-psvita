# FM-1 Vita

[![CI](https://github.com/jorgehontoriaj/m-vave-fm1-psvita/actions/workflows/ci.yml/badge.svg)](https://github.com/jorgehontoriaj/m-vave-fm1-psvita/actions/workflows/ci.yml)
[![Licencia: MIT](https://img.shields.io/badge/licencia-MIT-blue.svg)](LICENSE)
[![Plugins: GPL-3.0](https://img.shields.io/badge/plugins-GPL--3.0-orange.svg)](docs/plugins.md)

Firmwares abiertos del **M-VAVE FM-1** funcionando en una **PS Vita**, compilados como código nativo para su
Cortex-A9 (no es un emulador). La pantalla táctil muestra el panel del FM-1 con su disposición real: MASTER,
SELECT, PRESETS, ALGORITHM, KNOB1–4, los 14 botones, las 27 teclas y la pantalla de 240×240 de cada firmware.

> **English summary.** FM-1 Vita runs open-source firmwares for the M-VAVE FM-1 synthesizer natively on a PS Vita
> (homebrew, HENkaku/Ensō). The touch screen shows the FM-1's panel; physical buttons and sticks map to it.
> Ported to the PS Vita by one of the creators of [DjMirror](https://djmirror.com).
> MIT firmwares are built into the app; GPL ones ship as loadable `.suprx` plugins. Build and test without a Vita
> (desktop test, qemu-arm). Documentation is in Spanish; code comments are in English.

Portado a la PS Vita por uno de los creadores de [DjMirror](https://djmirror.com).

![Lunar Modulator en FM-1 Vita](docs/images/panel-lunar.png)

## Firmwares

**Dentro de la app** (MIT):

| Firmware | Autor | Qué es |
| --- | --- | --- |
| [Lunar Modulator](https://github.com/ip2k/lunar-modulator) | ip2k | FM6 (el núcleo FM de 6 operadores del FM-1 original, voces y bancos DX7 `.syx`), Plaits, Braids, baterías, ~30 efectos, arpegiador y secuenciador de 8 pistas |
| [Quod](https://github.com/tulpasoftworks/quod) | Kip DeCastro | Drones: una raíz y trece voces senoidales en intervalos justos |
| [Haunted FM-1](https://github.com/davidpryan/haunted-fm1) | David Ryan | Cinco firmwares: Half-Light, Midnight Route, Untrue Step, Voicemail y Worn Tape |
| Tone | FM-1 Vita | Sinte sencillo que usa todos los controles; la plantilla para portar firmwares |
| Diagnostics | FM-1 Vita | Prueba teclas, botones, perillas, LED, pantalla, audio y margen de CPU |

**Plugins** (GPL-3.0, un `.suprx` cada uno; ver [docs/plugins.md](docs/plugins.md)):

| Plugin | Autor | Qué es |
| --- | --- | --- |
| Lunar Modulator GPL | ip2k | Lunar con sus motores GPL: Acid Bass (303), Comet Kit (909), Crater Kit (808), Drawbar, Trio, Phase Bend |
| [Felucca](https://github.com/hugelton/Felucca) | Leo Kuroshita (Hügelton) | 13 motores, 4 pistas, secuenciador de 64 pasos, modo canción, matriz de modulación |
| [X0X](https://github.com/charlesvestal/fm1-x0x) | Charles Vestal | Groovebox al estilo ReBirth: 909, 808, dos 303 con generador de acid, troceador de breaks |
| [TRIBE](https://github.com/apiel/fm1-tribe) | apiel | Groovebox de 10 pistas con clips y efectos scatter |
| [Skiff](https://github.com/illuminus5/skiff) | illuminus5 | Groovebox de 6 pistas, 14 motores, 143 sonidos, acordes, ratchets, p-locks |
| [MAKU](https://github.com/okumurari2/maku) | okumurari2 | Máquina de ambiente siempre en marcha, pensada para interludios de DJ |

![Quod, Half-Light, X0X, TRIBE, Skiff y MAKU](docs/images/gallery.png)

Detalle de cada firmware y de lo que hace cada mando en él: [docs/firmwares.md](docs/firmwares.md).

## Instalación rápida

1. Necesitas una Vita con HENkaku o Ensō y VitaShell.
2. Descarga `fm1vita-<versión>.vpk` de [Releases](../../releases) e instálalo con VitaShell.
3. Para los plugins, descomprime `fm1vita-plugins-<versión>.zip` y copia los `.suprx` a `ux0:data/fm1vita/plugins/`.
4. Abre **FM-1 Vita** y elige un firmware.

Más detalle en [docs/install.md](docs/install.md). Los controles de la Vita están en [docs/controls.md](docs/controls.md).

## Compilar

En Debian/Ubuntu (o en WSL):

```sh
sudo apt install build-essential cmake autoconf automake libtool pkg-config libyaml-dev libzip-dev zlib1g-dev git \
    gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib llvm \
    python3 python3-pil python3-fonttools python3-numpy python3-scipy \
    pngquant qemu-user zip
scripts/setup-toolchain.sh      # vita-toolchain, stubs y vita-headers en deps/vita (una vez, ~2 min)
scripts/fetch-firmwares.sh      # los firmwares, en los commits de firmwares.lock, en deps/firmwares
./build.sh vita                 # -> build/vita/fm1vita.vpk
./build.sh plugins              # -> build/plugins/out/*.suprx
```

Las pruebas (no hace falta una Vita), las variables de `build.sh` y cómo publicar una versión están en
[docs/building.md](docs/building.md).

## Documentación

| Documento | Contenido |
| --- | --- |
| [docs/install.md](docs/install.md) | Instalar la app y los plugins, actualizar, dónde guarda los datos |
| [docs/controls.md](docs/controls.md) | Controles de la Vita y perillas sincronizadas con el firmware |
| [docs/firmwares.md](docs/firmwares.md) | Cada firmware y qué hace cada mando en él |
| [docs/building.md](docs/building.md) | Toolchain, compilación, pruebas, versiones |
| [docs/architecture.md](docs/architecture.md) | Cómo está hecho: hilos, interfaz `fw_core_t`, audio, estado, plugins |
| [docs/plugins.md](docs/plugins.md) | El formato de plugin y la familia Felucca |
| [docs/porting.md](docs/porting.md) | Cómo portar otro firmware |
| [docs/limitations.md](docs/limitations.md) | Limitaciones conocidas: del hardware, de la app, firmwares que faltan |
| [docs/troubleshooting.md](docs/troubleshooting.md) | Códigos de error conocidos y cómo informar de un fallo |
| [CHANGELOG.md](CHANGELOG.md) | Cambios por versión |
| [CONTRIBUTING.md](CONTRIBUTING.md) | Cómo colaborar |

## Estructura del repositorio

```
src/            la app: host de la Vita (main_vita.c), panel (ui.c), interfaz de núcleo (fw.h), plugins
cores/          un adaptador por firmware (lunar, quod, fm1base, felucca…) y los núcleos propios (tone, diag)
tests/          prueba de escritorio, prueba ARM en qemu, prueba de plugins en qemu
tools/          generadores y parches de compilación (assets, generadores de Felucca, ganchos de perillas)
scripts/        preparar el toolchain, descargar firmwares, empaquetar una versión
sce_sys/        icono y LiveArea de la Vita
third_party/    archivos de fm1-base (MPL-2.0) usados sin cambios
licenses/       licencias y avisos de terceros
docs/           documentación
firmwares.lock  repositorios y commits de los firmwares que se compilan
```

## Estado

Probado en una PS Vita real: instala, arranca, el menú carga los plugins, los firmwares se abren y suenan. Las pruebas
automáticas (escritorio y qemu) cubren sonido, pantalla, perillas en los dos sentidos, guardado y el contrato de
plugin de los 15 firmwares. Lo que no hace, lo que falta por comprobar en una Vita y los firmwares que aún no
están: [docs/limitations.md](docs/limitations.md).

## Licencias

- El código de FM-1 Vita es **MIT** ([LICENSE](LICENSE)).
- Cada firmware conserva su licencia. Los integrados en la app son MIT (con partes Apache-2.0, MPL-2.0, BSD y OFL);
  detalle en [licenses/NOTICE.md](licenses/NOTICE.md).
- Los plugins son **GPL-3.0**. Cada versión publica su código fuente completo y correspondiente
  (`fm1vita-plugins-src-<versión>.zip`).

«M-VAVE» y «FM-1» son marcas de sus dueños. Este proyecto no está hecho ni respaldado por M-VAVE y no contiene
firmware ni código de M-VAVE.
