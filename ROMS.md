# ROM requerida / Required ROM set

**Rygar (US set 1)** — Tecmo, 1986. Nombre de conjunto en MAME:
**`rygar`**. Nombre habitual del archivo: **`rygar.zip`**.

La receta está validada con **MAME 0.285**. La versión de MAME y la revisión
del juego son cosas distintas: el constructor necesita los contenidos US set 1
indicados aquí. Renombrar otro ZIP a `rygar.zip` no lo convierte en compatible.

No se admiten las revisiones japonesas, otras revisiones US ni bootlegs.
Un ZIP merged puede contener ROM adicionales; se ignoran, pero deben estar
presentes los 18 archivos siguientes. El nombre del ZIP puede ser diferente
si se pasa su ruta al constructor; sus miembros internos deben conservar
estos nombres.

El constructor comprueba **tamaño, CRC32 y SHA-1** de cada archivo antes de
generar el juego. No descarga ni incluye ROM.

| Archivo / File | Bytes | CRC32 | SHA-1 |
| --- | ---: | --- | --- |
| `5.5p` | 32768 | `062cd55d` | `656e29c890f5de964920b7841b3e11469cd20051` |
| `cpu_5m.bin` | 16384 | `7ac5191b` | `305f39d974f906f9bc24e9fe2ca58e647925ab63` |
| `cpu_5j.bin` | 32768 | `ed76d606` | `39c8a07e9a1f218ad088d00a2c9dfc993efafb6b` |
| `cpu_4h.bin` | 8192 | `e4a2fa87` | `ed58187dbbcf59358496a98ffd6c227a87d6c433` |
| `cpu_8k.bin` | 32768 | `4d482fb6` | `57ad838b6d30b49dbd2d0ec425f33cfb15a67918` |
| `vid_6k.bin` | 32768 | `aba6db9e` | `43eb6f4f92afb5fbc11adc7e2ab04878ab56cb17` |
| `vid_6j.bin` | 32768 | `ae1f2ed6` | `6e6a33e665ba0884b7f57e9ad69d3f51e41d9e7b` |
| `vid_6h.bin` | 32768 | `46d9e7df` | `a24e0bea310a03636af704a0ad3f1a9cc4aafe12` |
| `vid_6g.bin` | 32768 | `45839c9a` | `eaee5767d8b0b62b991c089ef51b922e89850b79` |
| `vid_6p.bin` | 32768 | `9eae5f8e` | `ed83b608ca57b9bf69fa866d9b8f55d16b7cff63` |
| `vid_6o.bin` | 32768 | `5a10a396` | `12ebed3952ff35a2c275cb27c915f82183048cd4` |
| `vid_6n.bin` | 32768 | `7b12cf3f` | `6b9d8cad6e15317df01bab0591fab09199ca6d40` |
| `vid_6l.bin` | 32768 | `3cea7eaa` | `1dd194d5672dfe71c2b27d2d7b76f5a611cff76f` |
| `vid_6f.bin` | 32768 | `9840edd8` | `f19a1a1d932214037144c533ad07ed81256c34e7` |
| `vid_6e.bin` | 32768 | `ff65e074` | `513c1bad336ef5d871f15d6ba8943020f98d1f4a` |
| `vid_6c.bin` | 32768 | `89868c85` | `f21550f40e7a177e95c40f2726c651f85ca8edce` |
| `vid_6b.bin` | 32768 | `35389a7b` | `a887a89f9bbb5979bb589468d80efba1f243690b` |
| `cpu_1f.bin` | 16384 | `3cc98c5a` | `ea1035be939ed1a994f3273b33412c85dda0973e` |

In English: supply your own **Rygar (US set 1)** ROM set, MAME short name
**rygar**. The complete file list and hashes above are required; other game
revisions are rejected. Merged ZIP extras are ignored.
