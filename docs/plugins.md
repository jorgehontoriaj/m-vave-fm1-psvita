# Plugins

Los firmwares con licencia MIT van dentro de la app. Los demás (GPL-3.0) van como plugins: un módulo `.suprx` por
firmware, que la app carga al elegirlo. Así la app sigue siendo MIT y cada plugin lleva su propia licencia.

## Ciclo de vida

1. Al arrancar, la app busca `*.suprx` en `ux0:data/fm1vita/plugins/` y en `app0:plugins/`.
2. Carga cada uno un momento para leer su nombre, autor y licencia, y lo descarga.
3. Al elegirlo en el menú, lo carga de nuevo, le devuelve su estado y empieza a sonar.
4. Al volver al menú (START + SELECT), guarda su estado y lo descarga.

Si un plugin no carga, su entrada del menú muestra el código de error ([troubleshooting.md](troubleshooting.md)).

## El contrato

Definido en [src/fw.h](../src/fw.h) y [src/plugin_main.c](../src/plugin_main.c):

```c
typedef struct fw_plugin_args {
    uint32_t magic, version, size;      /* FW_PLUGIN_MAGIC "FM1P", FW_PLUGIN_VERSION, sizeof */
    uint64_t (*clock_us)(void);         /* el reloj de la app */
    const fw_core_t **core;             /* salida: el núcleo del plugin */
    uint32_t *plugin_version;           /* salida: la versión para la que se compiló */
} fw_plugin_args_t;
```

`module_start` comprueba el número mágico y la versión, pone a cero su `.bss`, ejecuta sus constructores, guarda
el reloj y escribe su `fw_core_t`. Si la versión no coincide, no arranca y deja la suya en `plugin_version`: el menú
dice entonces «built for another version of FM-1 Vita». `FW_PLUGIN_VERSION` sube cuando cambia `fw_core_t` o los
servicios.

El plugin no importa nada: lleva su newlib (con un *heap* estático de 2 MiB, `src/newlib_glue.c`) y recibe el reloj
por la estructura. `build.sh` comprueba que no quede ningún símbolo sin resolver.

## Construir un plugin

Cualquier núcleo puede ser un plugin: basta con añadir su id a `PLUGINS`.

```sh
PLUGINS="felucca" ./build.sh plugins     # -> build/plugins/out/felucca.suprx
```

Para cada plugin, `build.sh`:

1. compila el núcleo con `src/plugin_main.c` y `src/newlib_glue.c`, con `-DFW_PLUGIN_CORE=fw_core_<id>`;
2. lo enlaza con `module_start` como entrada y comprueba que no queden símbolos sin resolver;
3. enlaza también `build/plugins/<id>/plugin_test` para qemu y lo ejecuta;
4. escribe `module.yml` y crea el `.suprx` con `vita-elf-create -n` y `vita-make-fself -s`.

## La familia Felucca

Felucca, X0X, TRIBE, Skiff y MAKU comparten la base de Felucca, y todos tienen un emulador web que compila el
firmware entero para el navegador (`web/emu/*_web.c`). `cores/felucca/core_felucca.c` compila ese mismo archivo
para la Vita, así que el firmware es el mismo que corre en el aparato, sin reescribir nada.

1. `tools/fe_gen.py` lee la lista de generadores de su `tools/build.py` y los ejecuta (fuentes, tablas, muestras)
   con la salida en `build/fe-gen/<firmware>/`.
2. `tools/fe_patch.py` copia el árbol del firmware a `build/fe-gen/<firmware>/tree/` y añade tres llamadas de solo
   lectura donde dibuja sus perillas: `FE_CARD` (cada tarjeta de perilla), `FE_CARD_CLEAR` y `FE_FOOT` (motor,
   sonido y página). No cambia nada más; la lista de cambios queda en `FE_PATCH.txt` de la copia. El checkout
   original no se toca.
3. `cores/felucca/knobs_*.h` traduce el estado del firmware a las perillas de SELECT, ALGORITHM y PRESETS.
4. X0X y TRIBE compilan además unidades sueltas de DSP y secuenciador (la lista va en `build.sh`).

Su estado es la imagen de la flash del aparato, comprimida con RLE (`FEF1`). X0X y TRIBE usan en su lugar el
almacén de objetos de su plataforma.

## Licencias

Los plugins son GPL-3.0. Cada *release* incluye:

- `fm1vita-plugins-<versión>.zip`: los `.suprx`, `LEEME.txt`, el texto de la GPL-3.0, `NOTICE-plugins.txt` (los
  repositorios y commits compilados) y las licencias y atribuciones de cada firmware (muestras CC0 incluidas);
- `fm1vita-plugins-src-<versión>.zip`: el código fuente completo y correspondiente: este repositorio, los árboles de
  cada firmware tal como se compilaron (con sus archivos generados) y Lunar Modulator.

`scripts/package-release.sh` genera ambos.
