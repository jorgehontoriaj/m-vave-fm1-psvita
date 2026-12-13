# Firmwares

Qué hace cada mando del panel en cada firmware. En todos, las perillas muestran el parámetro y el valor que
tienen **en el firmware** y siguen sus cambios ([controls.md](controls.md)). Para el manual completo de cada uno,
consulta su repositorio.

## Integrados (MIT)

### Lunar Modulator

ip2k · [ip2k/lunar-modulator](https://github.com/ip2k/lunar-modulator)

Firmware completo con una interfaz al estilo del de fábrica: barra superior, páginas HOME/FX/GLO/ARP/SEQ y popups.
**FM6** usa msfa, el núcleo FM de Google del que deriva el motor del FM-1 (vía Dexed), con voces DX7. Además trae
Macro y Macro Heavy (Plaits), Shapes (Braids), Six-Op FM, Drums y Sophie; unos 30 efectos; 4 sonidos con inserts;
arpegiador y secuenciador de 8 pistas con grabación, *locks* y metrónomo.

| Mando | Qué muestra y mueve |
| --- | --- |
| KNOB1–4 | Los parámetros de la página actual |
| ALGORITHM | El primer parámetro de lista del motor (modelo, forma, patch) |
| PRESETS | El motor |
| SELECT | La página |

Bancos DX7: pon archivos `.syx` en `ux0:data/fm1vita/lunar/` y se cargan al abrir Lunar en el banco de usuario de
FM6.

### Quod

Kip DeCastro · [tulpasoftworks/quod](https://github.com/tulpasoftworks/quod)

Instrumento de drones: una raíz y trece voces senoidales en intervalos justos, «cielo e infierno».

| Mando | Parámetro |
| --- | --- |
| SELECT | Viscosity |
| ALGORITHM | Slosh |
| KNOB1 | Heaven / hell |
| KNOB2 | Tilt |
| KNOB3 | Gate (0: pulsar una nota … 100: el drone) |
| KNOB4 | Drift |
| PRESETS | Spread |

### Haunted FM-1

David Ryan · [davidpryan/haunted-fm1](https://github.com/davidpryan/haunted-fm1) · sobre la plataforma
[fm1-base](https://github.com/charlesvestal/fm1-base) (Charles Vestal, MPL-2.0)

| Firmware | Qué es | SELECT | ALGORITHM | PRESETS |
| --- | --- | --- | --- | --- |
| Half-Light | Armonía como clima: acordes que se mueven bajo una presión que crece y se rompe | Pressure | Climate | Voice |
| Midnight Route | Una canción con forma antes que notas: una ruta de 16 estaciones | Station | Shape | City |
| Untrue Step | Garage sin rejilla: baterías que se van y vuelven cambiadas | Shuffle | Groove | Kit |
| Voicemail | Una voz que casi dice algo: formantes troceados | Pitch | Singer | Book |
| Worn Tape | Un loop que tocas una vez y que cada pasada desgasta | Age | Medium | Instrument |

KNOB1–4 son lo que el firmware dibuja en sus cuatro perillas. Guardan al pulsar SAVE, como en el FM-1.

### Tone

La plantilla para portar firmwares ([porting.md](porting.md)). SELECT: onda (seno, órgano, sierra, cuadrada) ·
ALGORITHM: detune/coro · KNOB1–4: nivel, ataque, relajación, brillo · PRESETS: preajuste (INIT, ORGAN, STRINGS,
CHIP, PAD).

### Diagnostics

| Mando | Función |
| --- | --- |
| SELECT | Prueba de audio: KEYS, SWEEP 20 Hz–20 kHz, L/R, NOISE, CLICK (metrónomo), TONE, SILENCE |
| ALGORITHM | Página: STATUS, COLOURS, GRADIENTS, GRID, MOTION |
| KNOB1–4 | Nivel · frecuencia/velocidad/tempo · panorama · estrés de CPU |
| PRESETS | Contador de detents |
| PLAY / REC / SAVE | Recorrido de LED / borrar tiempos / contar guardados |

La página STATUS muestra cada tecla, botón y encoder, la carga del hilo de audio (media y máxima), los buffers que
llegan tarde y cuántas veces se ha cargado el estado.

## Plugins (GPL-3.0)

### Lunar Modulator GPL

Lunar compilado con su interruptor GPL encendido. Añade Acid Bass (TB-303: Open303 con los rangos Devilfish y un
drive RAT), Comet Kit (TR-909) y Crater Kit (TR-808), de fm1-x0x, y Drawbar, Trio y Phase Bend, de Felucca. Los
mandos, como Lunar. Guarda su estado aparte del Lunar integrado.

### Familia Felucca

Felucca y sus derivados comparten la base. KNOB1–4 son siempre las cuatro tarjetas de perilla que dibuja el
firmware en pantalla.

| Firmware | SELECT | ALGORITHM | PRESETS |
| --- | --- | --- | --- |
| [Felucca](https://github.com/hugelton/Felucca) (Hügelton) | BPM, o lo que elijas en MENU > SELECT (página, mod wheel, velocidad) | Pista | Motor y sonido |
| [Skiff](https://github.com/illuminus5/skiff) (illuminus5) | BPM, o la página con BPM LOCK | Pista | Motor y sonido |
| [X0X](https://github.com/charlesvestal/fm1-x0x) (Charles Vestal) | Página (con HOME pulsado: BPM) | Parte: 909, 808, 303A, 303B, BREAK | Patrón («NEXT» si espera al compás) |
| [TRIBE](https://github.com/apiel/fm1-tribe) (apiel) | Lo asignado en GLO | Lo asignado en GLO | Lo asignado en GLO |
| [MAKU](https://github.com/okumurari2/maku) (okumurari2) | Macro 1 de la pista elegida | Macro 3 | Macro 2 |

En TRIBE, cada uno de los tres puede ser volumen, DJ filter, DJ reso, FX1, FX2 o BPM. En MAKU, KNOB1–4 son los
volúmenes de las cuatro pistas (PULSE, FLOOR, HAZE, VOICE); fuera del modo MAKU se comporta como Felucca.

El estado de estos firmwares es la flash del aparato (hasta 1 MiB, comprimida al guardar).
