# Componentes incluidos y procedencia

El programa no contiene las ROM de Rygar ni BIOS de Saturn. Las herramientas
independientes conservan sus licencias; los avisos se encuentran en `licenses/`
dentro de cada aplicación. El entorno interno utiliza firmware de PC libre
(SeaBIOS), no una BIOS de juego.

| Componente | Referencia de construcción | Fuentes |
| --- | --- | --- |
| Código del port y del constructor | RC1 | Este repositorio |
| libyaul | 6012f79f237773378c8014e70d8998ad95a38d98 | https://github.com/yaul-org/libyaul |
| GCC SH-2 | 14.2.0 | https://gcc.gnu.org/releases.html |
| Binutils SH-2 | Herramientas del SDK verificado | https://www.gnu.org/software/binutils/ |
| Python | 3.14.4, paquete Ubuntu | https://www.python.org/downloads/source/ |
| NumPy | 2.3.5 | https://github.com/numpy/numpy |
| Pillow | 12.1.1 | https://github.com/python-pillow/Pillow |
| MAME | 0.285, paquete Ubuntu | https://github.com/mamedev/mame/tree/mame0285 |
| FFmpeg | 8.0.1, paquete Ubuntu | https://ffmpeg.org/download.html |
| QEMU Linux | 10.2.1, paquete Ubuntu | https://www.qemu.org/download/ |
| QEMU Windows | 11.1.0, distribución 20260811 | https://qemu.weilnetz.de/w64/ |
| Linux | 7.0.0-44.44, paquete Ubuntu | https://archive.ubuntu.com/ubuntu/pool/main/l/linux/ |
| BusyBox y bibliotecas de sistema | Paquetes Ubuntu; versiones en PACKAGES.json | https://archive.ubuntu.com/ubuntu/ |
| AppImage type2-runtime | 20251108, extracción por defecto | https://github.com/AppImage/type2-runtime/tree/20251108 |
| Squashfuse | 0.5.2 | https://github.com/vasi/squashfuse/tree/0.5.2 |

`build_appimage_runtime.py` documenta y reproduce el único cambio del runtime:
activar por defecto su modo de extracción ya existente. Se conservan las
opciones estándar de AppImage. Las sumas SHA-256 de los archivos fuente y de
las dependencias descargadas se registran en la documentación de construcción.

MAME se ejecuta únicamente durante la construcción de los recursos de audio.
La versión de Saturn resultante utiliza código SH-2 nativo; no ejecuta MAME
ni QEMU. QEMU pertenece solamente a las aplicaciones de escritorio.
