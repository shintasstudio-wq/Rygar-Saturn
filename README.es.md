# Rygar-Saturn — constructor del port

Este programa construye la versión **RC1** de Rygar para Saturn usando
las ROM originales que aporte el usuario. Genera **CUE + 17 BIN para Fenrir**,
con lógica nativa SH-2, gráficos VDP1/VDP2, música CD-Audio y efectos SCSP.

## Aplicaciones para Windows y Linux

Descarga el paquete completo para tu sistema desde [Releases](https://github.com/shintasstudio-wq/Rygar-Saturn/releases).
Incluye todas las herramientas: solo necesitas tu ROM. No tienes que instalar
Python, MAME ni el SDK por separado.

[Uso del EXE y del AppImage](desktop/README.md).

Las instrucciones siguientes son para **construir desde el código fuente**.

## Requisitos

- Linux, Python 3.11 o posterior, Bash, Make, ripgrep, FFmpeg y xorrisofs.
- **MAME 0.285** con Lua, para generar el audio durante la construcción.
- SDK de Saturn **libyaul**, instalado con su compilador SH-2 y herramientas
  de imágenes de CD. Versión probada: libyaul
  `6012f79f237773378c8014e70d8998ad95a38d98`, GCC SH-2 14.2.0.
- Un ZIP propio de **Rygar (US set 1)**, conjunto MAME `rygar`.
  Se comprueban tamaño y hashes de sus 18 ROM. No sirve cualquier revisión.
  [Lista exacta de archivos y hashes](ROMS.md).

Los enlaces oficiales de MAME y libyaul están en [README.md](README.md).
En Windows se puede usar un entorno Linux mediante WSL; no se ha probado
una compilación nativa para Windows ni macOS.

## Construcción

Desde la carpeta del repositorio:

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
python build.py /ruta/rygar.zip --sdk /ruta/saturn-sdk
```

Si MAME no se encuentra automáticamente, añade `--mame /ruta/mame`.
La primera ejecución tarda varios minutos porque genera también toda la
música y los efectos a partir de las ROM. Las siguientes reutilizan las
capturas locales verificadas.

El resultado estará en **`output/Rygar-Saturn-Fenrir.zip`**. Extrae todos sus
archivos juntos y carga **`rygar_console.cue`** en Fenrir.

Para comprobar dependencias sin leer una ROM:

```sh
python build.py nada.zip --check --sdk /ruta/saturn-sdk
```

`--prepare-only` genera y verifica código, gráficos y audio sin compilar SH-2.
`--jobs 2` reduce los procesos simultáneos. `--output /ruta/destino` cambia
la carpeta de entrega.

## Contenido y controles

Conserva Start/Options, dificultad, vidas, textos English/Spanish, demo,
pausa, tres bezels y configuración en la memoria interna de Saturn.
Durante Continue se bloquea la pausa; tras continuar y soltar Start,
una nueva pulsación vuelve a pausar normalmente.

Cruceta: movimiento; A: ataque; B/C: salto; Start: pausa/reanudar.
L/R cambian el bezel si está activado. En el título, L+R+Start comienza una
partida invencible. La salida NTSC es 320×224 con el juego original 256×224
centrado, sin recortes.

El repositorio no incluye ROM, BIOS, música extraída, efectos grabados,
código de juego generado ni imágenes de CD. La compilación no necesita BIOS.
Los recursos originales se generan localmente; no se suben a GitHub.
Los dibujos adicionales de carga/pausa y los laterales del bezel se incluyen
como recursos del port. No hay intérprete del arcade ejecutándose en Saturn.

[Verificación de la construcción](VALIDATION.md). La música 3C mantiene la
repetición provisional de la versión de referencia.
