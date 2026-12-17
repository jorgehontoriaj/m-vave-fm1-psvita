# Limitaciones conocidas

Lo que FM-1 Vita no hace, lo que no se ha podido comprobar y por qué. Se actualiza con cada versión.

## Del hardware y del aparato original

| Limitación | Motivo |
| --- | --- |
| No ejecuta el firmware de fábrica de M-VAVE | Es propietario y no se puede distribuir. Emularlo instrucción a instrucción (como hace [fm1-emu](https://github.com/joakimeriksson/fm1-emu)) no cabe en la CPU de la Vita a tiempo real; por eso cada firmware se compila de forma nativa |
| No hay MIDI ni audio por USB | La Vita no tiene USB *host* |
| No hay MIDI por Bluetooth | La Vita no expone MIDI por Bluetooth a las aplicaciones |
| Sin entrada de audio ni *sampling* desde el micrófono | La app no conecta la entrada de audio de la Vita a los firmwares |
| Las teclas no tienen velocidad ni *aftertouch* | La pantalla táctil de la Vita no mide presión: cada nota llega con la velocidad fija que use el firmware |
| La pantalla del firmware se ve a 1,25× (300×300 px) | La pantalla de la Vita (960×544) tiene que repartir el espacio con las 27 teclas y los mandos |
| Tocar teclas y girar perillas a la vez depende del táctil | El táctil frontal de la Vita reconoce hasta 6 dedos |

## Comprobación en una Vita real

La app y los plugins se han probado a fondo en el ordenador (prueba de escritorio) y en `qemu-arm` con el mismo
código ARM. En una Vita real se ha comprobado la instalación, el arranque, el menú, la carga de plugins, el sonido
y los mandos. **Sin confirmar todavía en una Vita:**

- **X0X** con la corrección del error `0x800F0516` (alineación del segmento de datos). La causa es la más probable,
  pero no está confirmada.
- **El margen de CPU** de cada firmware. Se mide en Diagnostics (página STATUS), pero no hay medidas de todos los
  firmwares en la Vita. Los grooveboxes con muchas pistas (TRIBE, Skiff) son los que más exigen.
- **El nuevo volumen (02.20):** ganancia de MASTER, limitador y puerto de audio MAIN a 48 kHz.
- **Que el estado de los plugins grande** (hasta 1 MiB) se guarde y se recupere bien en la tarjeta de memoria.
- **La carga de bancos DX7 `.syx`** en Lunar desde `ux0:data/fm1vita/lunar/`.

qemu no reproduce el cargador de módulos de la Vita: los errores de formato de un `.suprx` (como `0x800F0516`) solo
aparecen en el aparato.

## De la app

- **El estado de la familia Felucca solo se carga al arrancar el firmware.** Su `state_set` devuelve error si el
  firmware ya está sonando; la app siempre lo llama antes, así que no afecta al uso normal.
- **El tamaño máximo del estado es 1 MiB + 4 KiB** (`STATE_MAX`), suficiente para la flash de la familia Felucca.
- **Los plugins se leen al abrir la app:** si copias uno nuevo, cierra la app del todo y vuelve a abrirla.
- **Un plugin solo funciona con la versión de la interfaz para la que se compiló** (`FW_PLUGIN_VERSION`): usa los
  plugins de la misma *release* que la app.
- **El limitador de salida cambia el sonido si MASTER está muy alto:** con **LIM** encendido está recortando picos.
- **Por debajo de 48 kHz el audio sale por el puerto BGM**, el de la música de fondo del sistema.

## Firmwares que no están (todavía)

| Firmware | Licencia | Por qué no está |
| --- | --- | --- |
| [SLOOP](https://github.com/isod89/sloop-fm1) | GPL-3.0 | No tiene emulador web ni versión de escritorio de la que partir; habría que imitar su plataforma (pantalla, teclas, encoders, flash, doble núcleo) |
| [Hortator](https://github.com/DeadActive/hortator) | GPL-3.0 | Su carpeta `web/` es un editor e instalador, no un emulador; mismo caso que SLOOP |
| [LOOM-8](https://github.com/charlesvestal/fm1-loom) | MPL-2.0 | Es de fm1-base, pero usa unas 78 funciones de la plataforma que `cores/fm1base/plat_vita.c` aún no implementa, y bancos generados |
| [CHOPPAH](https://github.com/profikid/fm1-break-choppah) | MPL-2.0 | Igual que LOOM-8: unas 36 funciones de plataforma pendientes y sus *breaks* generados |
| [J6](https://github.com/JackieAlacrity2373/fm1-j6), [VNL-1](https://github.com/pianomansam/fm1-vnl) | MPL-2.0 / GPL-3.0 | Sin evaluar todavía |
| Los que dependen del SDK binario de JieLi o del motor de M-VAVE | — | No se pueden compilar fuera del aparato |

Al completar la plataforma de fm1-base (LOOM-8, CHOPPAH, J6) entrarían todos los firmwares hechos sobre ella. Cómo
portar uno: [porting.md](porting.md).

## De la familia Felucca

- **Se compila desde su emulador web.** Si un firmware cambia la forma en que dibuja sus perillas,
  `tools/fe_patch.py` puede dejar de encontrar dónde poner sus ganchos: el firmware funciona, pero las perillas del
  panel quedan vacías. Por eso cada firmware está fijado a un commit en `firmwares.lock`.
- **Las perillas SELECT, ALGORITHM y PRESETS** se leen del estado interno de cada firmware (`knobs_*.h`); en
  menús o páginas poco habituales pueden no reflejar lo que hace el mando en ese momento.
- **En X0X falta el valor de algunas perillas** cuando el firmware no dibuja esa tarjeta.

## De licencias

- **Los firmwares GPL no pueden ir dentro de la app** sin convertir el VPK en GPL: por eso son plugins, y cada
  versión publica su código fuente completo.
- **Lunar Modulator integrado va sin sus módulos GPL** (Acid Bass, Comet Kit, Crater Kit, Drawbar, Trio, Phase Bend):
  están en el plugin Lunar Modulator GPL.
- **De Quod se usa solo su motor** (MIT): su carpeta `fm1/` es GPL y no se compila.

## Del entorno de compilación

- **Solo se ha probado en Ubuntu 24.04.** En Windows debería funcionar con WSL y en otras distribuciones con los
  mismos paquetes, pero no está probado; macOS tampoco.
- **No usa el VitaSDK completo:** `scripts/setup-toolchain.sh` compila solo vita-toolchain y los *stubs* necesarios
  con el `arm-none-eabi-gcc` del sistema. Un VitaSDK estándar no se ha probado con este `build.sh`.
- **Las fuentes generadas dependen de Pillow y fontTools:** con otras versiones, los `.suprx` pueden salir con
  algún píxel distinto en el texto.
- **La integración continua consume minutos de GitHub Actions** en un repositorio privado: varios minutos por
  ejecución, más la primera vez, porque compila el toolchain (luego queda en caché).
