# Controles

![El panel](images/panel-felucca.png)

## La Vita y el FM-1

| Vita | FM-1 |
| --- | --- |
| Tocar las teclas (varios dedos; deslizar = glissando) | Teclado de 27 teclas (F3–G5) |
| Tocar los botones | FX SCL ENV LFO EDIT GLO / HOME SAVE ARP SEQ PLAY REC, OCT− OCT+ |
| Arrastrar una perilla hacia arriba o a la derecha | Girarla en sentido horario |
| L / R | OCT− / OCT+ |
| START / SELECT | PLAY / HOME |
| △ □ ○ ✕ | FX / SEQ / REC / SCL |
| Cruceta ← → | Elegir perilla (anillo ámbar) |
| Cruceta ↑ ↓ | Girar la perilla elegida: un paso por pulsación; mantenida, repite cada vez más rápido |
| Stick derecho | Girar la perilla elegida de forma continua (despacio cerca del centro) |
| Stick izquierdo | PRESETS paso a paso: cada empujón, un paso (arriba o derecha = siguiente) |
| START + SELECT durante 1 s | Volver al menú de firmwares |

Mientras mantienes pulsado un botón, debajo de la bandeja aparece lo que hace en el firmware actual (en Quod,
por ejemplo, `SCL: SHIFT`). Los botones y las teclas se encienden con los LED que enciende el firmware.

## MASTER

MASTER es el volumen de salida, independiente del firmware:

- 0 es silencio (el firmware sigue funcionando).
- Hacia 35 deja el nivel del firmware tal cual; por encima amplifica, hasta +18 dB en 100. Los firmwares dejan
  mucho margen porque en el FM-1 los sigue un amplificador de cascos; en los altavoces de la Vita hace falta
  subirlos.
- Un limitador a −1 dBFS evita que la ganancia distorsione. Si está recortando mucho, aparece **LIM** junto a
  `VOL`: baja un poco MASTER.
- Cada firmware recuerda su posición de MASTER, porque sus niveles son muy distintos.

## Perillas sincronizadas con el firmware

Bajo cada perilla aparece el parámetro que mueve **en el firmware** y su valor tal como lo escribe el firmware
(«Breath 27 s», «Model Wavetable»). El aro de puntos marca dónde está. Funciona en los dos sentidos:

- girar la perilla en la Vita cambia el valor en el firmware;
- si el firmware lo cambia por su cuenta (un preset, otro motor, otra página, el secuenciador), la perilla lo
  muestra en el siguiente fotograma.

Una perilla sin función en ese momento aparece vacía. Qué controla cada mando en cada firmware:
[firmwares.md](firmwares.md).

## El menú

Al abrir la app aparece el menú de firmwares (o el último usado, si solo hay uno). Toca uno, o elige con la
cruceta y pulsa ✕. La lista se desplaza si no cabe. Cada entrada muestra el autor, la licencia y una
descripción; los plugins llevan la etiqueta **PLUGIN** y, si no cargan, el código de error en rojo.
