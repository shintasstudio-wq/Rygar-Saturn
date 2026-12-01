# Aplicaciones autónomas RC1

Las aplicaciones de escritorio incluyen Python, NumPy, Pillow, MAME 0.285,
FFmpeg, libyaul, el compilador SH-2 y las herramientas de imágenes de CD.
El usuario solo debe aportar su propio ZIP **Rygar (US set 1)**.

## Uso

- **Windows 10/11 x64:** abre el EXE y elige una carpeta para el programa.
  No requiere permisos de administrador ni instalar WSL. Inicia el programa
  desde el acceso directo creado.
- **Linux x86-64:** marca el AppImage como ejecutable y ábrelo. La extracción
  automática permite usarlo incluso sin FUSE instalado.

El programa abre una interfaz local en el navegador. Selecciona la ROM y pulsa
**Crear versión para Saturn**. Al terminar, usa **Guardar disco de Saturn**.
Extrae todos los archivos del ZIP juntos y carga **rygar_console.cue** en Fenrir.
Guarda el resultado antes de pulsar **Cerrar programa**. **Cancelar construcción**
permite detener el trabajo y elegir otra ROM.

Se recomiendan **8 GB de RAM y 4 GB libres de disco**. El proceso puede tardar
bastante, especialmente sin aceleración de virtualización. La ROM se procesa
localmente, sin conexión a Internet. No se incluye ninguna ROM ni BIOS de juego.
La interfaz escucha únicamente en localhost y utiliza una sesión aleatoria.

## Arquitectura y reconstrucción del paquete

Las dos aplicaciones incorporan el mismo entorno Linux de construcción.
El disco base limpio es de solo lectura y cada ejecución usa una copia temporal
de los cambios. La ROM y los archivos intermedios no se escriben en el disco
base distribuido. QEMU ejecuta el entorno en ambos sistemas; en Linux se utiliza
KVM cuando está disponible y se permite su uso, con alternativa por software.
En Windows funciona sin activar componentes adicionales del sistema.

El frontend nativo está en `launcher.c`; la interfaz local en `index.html` y
`server.py`. `stage_runtime.py` recoge las herramientas y dependencias de un
SDK verificado. `package_runtime.py` genera el disco limpio, compila los
lanzadores y construye los paquetes. Los ejecutables de terceros conservan sus
avisos de licencia en `licenses/` dentro de cada aplicación.

El AppImage usa el runtime oficial type2 de AppImage (20251108), con el modo de
extracción activado por defecto. El código de reconstrucción y el cambio se
incluyen con las fuentes. No exige instalar FUSE en el equipo del usuario.

Para desarrollar el empaquetador se necesita Linux, el SDK de Saturn y las
herramientas de empaquetado. Estos requisitos son del desarrollador, no del
usuario que descarga el EXE o el AppImage.
