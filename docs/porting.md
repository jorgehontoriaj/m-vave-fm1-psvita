# Portar un firmware

## ¿Encaja?

| Tipo de firmware | Esfuerzo |
| --- | --- |
| Hecho sobre **fm1-base** (como Haunted FM-1) | Una línea en `build.sh` |
| De la **familia Felucca** con emulador web (`web/emu/*_web.c`) | Una línea en `build.sh`, y opcionalmente un `knobs_<id>.h` |
| Con el motor separado del hardware (como Quod, que tiene versiones AU, VST y web) | Un adaptador pequeño |
| Escrito directamente sobre el hardware del FM-1 | Un adaptador que imite su plataforma (pantalla, teclas, encoders, flash) |
| Dependiente del SDK binario de JieLi o del motor de M-VAVE | No portable |

**La licencia decide dónde va:** un firmware MIT (o compatible) puede ir dentro de la app; uno GPL tiene que ser un
plugin, porque dentro de la app convertiría el VPK en GPL.

## Un firmware nuevo desde cero

1. Copia `cores/tone/` como `cores/<id>/` y renombra el descriptor a `fw_core_<id>`.
2. Conecta el motor del firmware:
   - `render()` hace **todo**: audio, tick de 1 ms, bucle principal y pantalla. Se llama desde el hilo de audio.
   - `button`, `key` y `enc` llegan desde el hilo principal: mételos en una cola o hazlos atómicos (como `tone`).
   - `screen()` devuelve 240×240 en RGB565 con los bytes invertidos, como el panel del FM-1.
   - `state_get` y `state_set` devuelven el estado como bytes. Si el firmware tiene su propio formato de copia de
     seguridad, úsalo: así los estados se pueden pasar entre el FM-1 y la Vita.
3. Añade en `build.sh` una función:

   ```sh
   core_<id>() { SRCS="$SRCS cores/<id>/core_<id>.c <fuentes del firmware>"; INC="$INC -I<sus cabeceras>"; }
   ```

   y su id en `CORES` (integrado) o en `PLUGINS` (plugin). Si el firmware está en otro repositorio, añádelo a
   `firmwares.lock`.
4. Perillas sincronizadas: implementa `enc_name`, `enc_level` y `enc_text`. El panel los llama en cada fotograma
   desde el hilo principal, así que publica una copia desde el hilo de audio con un *seqlock*, como
   `cores/lunar` y `cores/fm1base`.
5. Pruébalo:

   ```sh
   CORES="<id>" ./build.sh host && mkdir -p out && build/host/host_test out 60
   CORES="<id>" ./build.sh armtest && qemu-arm -cpu cortex-a9 build/armtest/arm_test
   ```

   `host_test` falla si el firmware no suena, no dibuja, o si alguna perilla con nombre no refleja los cambios en
   los dos sentidos.

## Un firmware de fm1-base

```sh
core_<id>() { fm1base_app <id> <carpeta> "<Nombre>" "<descripción>" <P_SELECT> <P_ALGORITHM> <P_PRESETS>; }
```

Los tres últimos son los parámetros que mueven SELECT, ALGORITHM y PRESETS en ese firmware.
`cores/fm1base/plat_vita.c` le da la plataforma: botones, teclas, encoders, pantalla, LED y guardado.

## Un firmware de la familia Felucca

```sh
core_<id>() { felucca_app <id> <carpeta> <archivo_web.c> "<defines>" "<Nombre>" "<autor>" "<descripción>" \
    "<unidades extra>"; }
```

- `<archivo_web.c>`: el de `web/emu/` que compila todo el firmware para el navegador.
- `<defines>`: los que usa su `web/emu/build.sh`, más `-DFE_KNOBS=\"knobs_<id>.h\"` si tiene su propio mapeo de
  SELECT, ALGORITHM y PRESETS.
- `<unidades extra>`: las fuentes que su `web/emu/build.sh` compila aparte (la variable `U`).

Si su código de dibujo de perillas no es el de Felucca, añade sus ganchos en `tools/fe_patch.py`. Detalle:
[plugins.md](plugins.md).

## Errores frecuentes

- **Llamadas de cola a funciones del sistema:** `build.sh` las detecta. Si aparecen, comprueba que el núcleo se
  compila con los `CF` de `build.sh` (incluyen `-fno-optimize-sibling-calls`).
- **Símbolos repetidos entre firmwares:** enlaza el firmware aparte y deja solo `fw_core_<id>` global, como
  `fm1base_app` y `felucca_app`.
- **`int32_t` distinto:** en newlib es `long`; si el código C++ sobrecarga por tipo, usa
  `-include cores/lunar/vita_prelude.h`.
- **Estado demasiado grande:** el máximo es `STATE_MAX` en `src/main_vita.c` (1 MiB + 4 KiB).
