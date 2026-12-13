# Instalar

## Requisitos

- Una PS Vita o PS TV con HENkaku o Ensō (firmware 3.60–3.74).
- [VitaShell](https://github.com/TheOfficialFloW/VitaShell) para instalar el `.vpk` y copiar archivos.

## La app

1. Descarga `fm1vita-<versión>.vpk` de la página de *Releases*.
2. Cópialo a la Vita. Puedes usar el servidor FTP de VitaShell (pulsa SELECT en VitaShell y conéctate a la
   dirección que muestra, `ftp://<ip>:1337`) o un cable USB.
3. En VitaShell, sitúate sobre el `.vpk` y pulsa ✕ para instalarlo.
4. Abre **FM-1 Vita** desde la pantalla de inicio.

Para actualizar, instala el `.vpk` nuevo encima: los datos se conservan.

## Los plugins

1. Descomprime `fm1vita-plugins-<versión>.zip`.
2. Copia los `.suprx` que quieras a `ux0:data/fm1vita/plugins/`. Crea la carpeta si no existe.
3. Abre la app: los plugins aparecen al final del menú, marcados **PLUGIN**.

Un plugin solo ocupa memoria mientras lo usas: se carga al elegirlo y se descarga al volver al menú. Si alguno no
carga, el menú muestra el código de error en su lugar ([troubleshooting.md](troubleshooting.md)).

Los plugins tienen que ser de la misma versión que la app, o de una compatible: el menú dice si un plugin es de
otra versión de la interfaz.

## Datos

Todo está en `ux0:data/fm1vita/`:

| Archivo | Qué es |
| --- | --- |
| `<id>.state` | El estado de cada firmware. Se guarda unos segundos después de cada cambio y al volver al menú |
| `<id>.volume` | La posición de MASTER de ese firmware |
| `volume` | La última posición de MASTER (para los firmwares que aún no tienen la suya) |
| `last` | El último firmware usado |
| `trace.txt` | Los pasos del último arranque de un firmware: si algo falla, la última línea dice dónde |
| `<id>/` | Archivos que se entregan al firmware al arrancar, como bancos DX7 `.syx` en `lunar/` |
| `plugins/` | Los plugins |

El estado de Quod es una copia de seguridad del FM-1 (`.quodstate`), así que puedes pasar estados entre el FM-1,
la app de Mac, el navegador y la Vita.

Para empezar de cero un firmware, borra su `<id>.state`.

## Desinstalar

Borra la app desde la pantalla de inicio (mantén pulsado el icono) y la carpeta `ux0:data/fm1vita/`.
