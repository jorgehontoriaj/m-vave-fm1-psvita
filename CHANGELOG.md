# Cambios

Formato basado en [Keep a Changelog](https://keepachangelog.com/es-ES/1.1.0/). La versión es la `APP_VER` del VPK.

## [02.21] - 2026-12-17

### Corregido
- El volumen de MASTER por defecto pasa de 60 a 80 para evitar una salida demasiado baja en la primera ejecución.

## [02.20] - 2026-12-13

Primera versión pública.

### Añadido
- Documentación completa (`docs/`), con las limitaciones conocidas (`docs/limitations.md`).
- Compilación reproducible: toolchain y firmwares fijados, pruebas en el escritorio y en qemu, integración continua
  y publicación automática de versiones.

### Cambiado
- MASTER llega hasta +18 dB; un limitador a −1 dBFS evita la distorsión y muestra **LIM** cuando recorta.
- Cada firmware recuerda su posición de MASTER (`<id>.volume`); por defecto 60.
- A 48 kHz el audio sale por el puerto MAIN (el de los juegos), con BGM como alternativa.

## [02.10] - 2026-12-12

### Añadido
- Plugins de la familia Felucca: Felucca, X0X, TRIBE, Skiff y MAKU.
- Perillas sincronizadas en esos plugins: KNOB1–4 muestran las tarjetas de perilla del firmware, y SELECT,
  ALGORITHM y PRESETS lo que hacen en cada uno (BPM, pista, sonido, patrón, macros…).
- El estado de cada firmware puede ocupar hasta 1 MiB + 4 KiB.

### Corregido
- X0X no cargaba (`0x800F0516`): el segmento de datos de los módulos termina alineado.

## [02.00] - 2026-12-12

### Añadido
- Formato de plugin (`.suprx`) para los firmwares GPL, y el plugin Lunar Modulator GPL.
- Firmwares integrados de Haunted FM-1 (Half-Light, Midnight Route, Untrue Step, Voicemail, Worn Tape) sobre una
  implementación de la plataforma fm1-base.
- Lunar Modulator integrado (sin sus módulos GPL), con carga de bancos DX7 `.syx`.
- Perillas sincronizadas en los dos sentidos en todos los firmwares.
- Menú desplazable con autor, licencia, descripción y errores de carga.

## [01.x] - 2026-12-12

### Añadido
- Primera versión: Quod, Tone (plantilla) y Diagnostics, panel del FM-1 en la pantalla táctil, MASTER, estado por
  firmware, stick izquierdo en PRESETS y repetición progresiva de la cruceta.

### Corregido
- Error `0x8010113D` al instalar (imágenes de LiveArea de 4 bits).
- Cierre `C2-12828-1` al abrir Quod y Diagnostics (llamadas de cola Thumb a funciones del sistema).
