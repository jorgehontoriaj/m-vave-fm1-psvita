# Arquitectura

FM-1 Vita no emula el FM-1: compila cada firmware como un **núcleo** (*core*) nativo para el Cortex-A9 de la Vita
y le da lo que el firmware espera del aparato: las teclas, los botones, los encoders, la pantalla, los LED, el
reloj y un sitio donde guardar.

```
            ┌──────────────── app (main_vita.c) ────────────────┐
 táctil ──► │ hilo principal (CPU 0)          hilo de audio (CPU 1)│
 botones ─► │  ui.c: panel, menú, mandos  ──cola──►  core->render() │──► puerto de audio
 sticks ──► │  30 fps, pantalla 960×544  ◄─seqlock─  pantalla, LED, │    (MAIN 48 kHz / BGM)
            │  guardado del estado              perillas, estado  │
            └─────────────────────────────────────────────────────┘
                        ▲ núcleos integrados (MIT)   ▲ plugins .suprx (GPL)
```

## La interfaz de un núcleo: `fw_core_t`

Todo firmware se ve igual desde la app ([src/fw.h](../src/fw.h)):

| Campo | Qué hace |
| --- | --- |
| `id`, `name`, `author`, `license`, `about` | Identidad y lo que muestra el menú |
| `rate` | Frecuencia de salida (44 100 o 48 000 Hz) |
| `init`, `render(l, r, n)` | Arrancar; producir `n` muestras estéreo. `render` hace **todo** el trabajo del firmware: audio, su tick de 1 ms, su bucle principal y su pantalla |
| `button`, `key`, `enc` | Eventos del panel |
| `screen(&seq)` | Su pantalla de 240×240 en RGB565 (bytes invertidos, como el panel del FM-1) |
| `leds` | Los LED de los botones y las teclas |
| `enc_name`, `enc_level`, `enc_text` | Qué mueve cada encoder, dónde está y su valor en texto: las perillas sincronizadas |
| `state_get`, `state_set` | Su estado como bytes |
| `import_file` | Opcional: archivos del usuario (bancos DX7 `.syx`) |
| `btn_name` | Opcional: qué hace cada botón en este firmware |

El firmware no abre archivos ni crea hilos: la app hace las dos cosas por él. Por eso el mismo núcleo corre en la
Vita, en la prueba de escritorio y en qemu sin cambios.

## Hilos

- **Hilo de audio** (CPU 1, 256 KiB de pila): llama a `render` en bloques de 512 muestras y escribe el resultado en
  el puerto de audio. El firmware vive **solo** en este hilo.
- **Hilo principal** (CPU 0, 1 MiB de pila): lee el táctil y los mandos, dibuja el panel a 30 fps y guarda el
  estado.

Los eventos del panel van al hilo de audio por colas de un productor y un consumidor. Lo que el panel lee del
firmware (pantalla, LED, perillas, estado) se publica con un *seqlock*: el hilo de audio escribe una copia y el
principal la lee sin bloquearlo. Así el audio nunca espera a la interfaz.

## Salida de audio

`out_stage` ([src/ui.c](../src/ui.c)) es el último paso: aplica MASTER (ley cuadrática hasta +18 dB), un limitador de
picos a −1 dBFS (ataque instantáneo, relajación de ~120 ms) y convierte a 16 bits. A 48 kHz usa el puerto MAIN
(el de los juegos); a otras frecuencias, BGM.

## Estado

Cada firmware guarda su estado en `ux0:data/fm1vita/<id>.state`. La app lo pide con `state_get` unos segundos después
del último cambio y al salir, y solo escribe si ha cambiado. Al arrancar el firmware lo devuelve con `state_set`
justo después de `init` y antes del primer `render`. El máximo es 1 MiB + 4 KiB (la flash de la familia Felucca, que
se guarda comprimida).

## Adaptadores

Cada familia de firmwares tiene un adaptador en `cores/`:

| Adaptador | Firmwares | Cómo |
| --- | --- | --- |
| `cores/quod` | Quod | Su motor ya tiene una interfaz de *host*; solo se renombra |
| `cores/lunar` | Lunar Modulator (y su plugin GPL) | Envuelve su aplicación web (`fm1_app_*`): cola de eventos, render en bloques de 64, dibujo a 30 fps |
| `cores/fm1base` | Haunted FM-1 y otros de fm1-base | Implementa la plataforma `plat.h` de fm1-base: entradas atómicas, LED, almacén en RAM |
| `cores/felucca` | Felucca, X0X, TRIBE, Skiff, MAKU | Compila su emulador web (`web/emu/*_web.c`); ver [plugins.md](plugins.md) |
| `cores/tone`, `cores/diag` | Propios | Ejemplos completos de la interfaz |

Varios firmwares definen los mismos símbolos globales (`app_init`, `ui`…). Para que convivan en un ejecutable, cada
uno se enlaza por separado (`ld -r`) y después `objcopy --keep-global-symbol=fw_core_<id>` deja visible solo su
descriptor.

## Plugins

Un plugin es un módulo de la Vita (`.suprx`) con un único núcleo. La app lo carga con `sceKernelLoadStartModule` y
le pasa una estructura `fw_plugin_args_t` (número mágico, versión, el reloj y dónde dejar su `fw_core_t`). El
plugin no importa nada del sistema ni de la app: lleva su propia newlib y recibe todo por esa estructura. Al
volver al menú se descarga. Detalle: [plugins.md](plugins.md).

## La compilación

- `arm-none-eabi-gcc` con newlib, `-mcpu=cortex-a9 -mthumb -mfloat-abi=hard -mfpu=neon`, como VitaSDK.
- `vita.ld`: dos segmentos (código y datos, este alineado a 64 KiB); los *stubs* de importación quedan como
  secciones sueltas, una por biblioteca, como espera `vita-elf-create`; el segmento de datos termina alineado a 16.
- `_start` pone a cero `.bss`, ejecuta los constructores y crea el hilo principal.
- `-fno-optimize-sibling-calls`: sin llamadas de cola. Un `b.w` Thumb hacia un *stub* de importación (código ARM)
  lleva una reubicación `R_ARM_THM_JUMP24` que el cargador de la Vita vuelve a aplicar sin el *veneer* del enlazador,
  y la llamada salta a código ARM en modo Thumb: el cierre C2-12828-1. `build.sh` comprueba que no quede ninguna.
- Las imágenes de LiveArea tienen que ser PNG de 8 bits con paleta: las de 4 bits dan el error 0x8010113D al
  instalar (`tools/make_assets.py`).
- `int32_t` es `long` en newlib y `int` en VitaSDK; `cores/lunar/vita_prelude.h` lo iguala para el código C++ que
  lo distingue.

## Pruebas

- `tests/host_test.c`: todos los núcleos en el PC, con la misma interfaz; WAV, capturas y perillas.
- `tests/arm_test.c`: el código ARM de la app en `qemu-arm`, con llamadas al sistema de Linux en lugar de las de la
  Vita.
- `tests/plugin_test.c`: cada plugin enlazado como un ejecutable de qemu que llama a `module_start` como la app.
