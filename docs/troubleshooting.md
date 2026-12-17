# Problemas conocidos

## Códigos de error

| Código | Dónde | Causa | Solución |
| --- | --- | --- | --- |
| `0x8010113D` | Al instalar el VPK | Imágenes de LiveArea en PNG de 4 bits | Corregido: `tools/make_assets.py` las genera de 8 bits |
| `C2-12828-1` | Al abrir un firmware | Salto Thumb a una función del sistema sin *veneer* (ver [architecture.md](architecture.md)) | Corregido: `-fno-optimize-sibling-calls` y una comprobación en `build.sh` |
| `0x800F0516` | Menú, en un plugin | El segmento de datos del módulo terminaba sin alinear (causa más probable) | Corregido en 02.10 (pendiente de confirmar en una Vita): `vita.ld` alinea el final de los datos |
| «built for another version of FM-1 Vita» | Menú, en un plugin | Plugin de otra versión de la interfaz | Usa los plugins de la misma *release* que la app |
| «the plugin refused to start» | Menú, en un plugin | `module_start` devolvió error | Abre un issue con `trace.txt` |

## Se cierra al abrir un firmware

`ux0:data/fm1vita/trace.txt` guarda los pasos del último arranque de un firmware. La última línea dice dónde se
quedó: al cargar el plugin, en `init`, al devolverle el estado o en el primer `render`.

Si se cierra siempre con el mismo firmware, borra su `ux0:data/fm1vita/<id>.state` por si el estado guardado
está dañado.

## Suena bajo

Sube MASTER: por encima de ~35 amplifica hasta +18 dB. El valor por defecto es 80; si aparece **LIM**, el limitador
está recortando; baja un poco. Cada firmware recuerda su propio MASTER.

## No aparece un plugin

- Comprueba que está en `ux0:data/fm1vita/plugins/` y termina en `.suprx`.
- El menú solo lee los plugins al abrir la app: ciérrala del todo y vuelve a abrirla.

## Informar de un fallo

Abre un *issue* con:

1. la versión de la app y de los plugins (la de la *release* que instalaste);
2. el modelo de Vita y su firmware (3.60, 3.65…);
3. qué hiciste y qué pasó;
4. una foto de la pantalla y el archivo `ux0:data/fm1vita/trace.txt`.
