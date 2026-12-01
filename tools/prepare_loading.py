#!/usr/bin/env python3
"""Convert the approved loading artwork into a boot-only Saturn indexed sprite."""
from pathlib import Path
import struct
from PIL import Image
ROOT=Path(__file__).resolve().parents[1]
im=Image.open(ROOT/'assets/loading/rygar_loading_source.png').convert('RGB')
# Area filtering preserves the approved composition at the actual framebuffer size.
im=im.resize((320,224),Image.Resampling.BOX)
im=im.quantize(colors=256,method=Image.Quantize.MEDIANCUT,dither=Image.Dither.NONE)
indices=im.tobytes();palette=im.getpalette()
words=[0x8000|((palette[i*3]>>3))|((palette[i*3+1]>>3)<<5)|((palette[i*3+2]>>3)<<10) for i in range(256)]
(ROOT/'saturn/cd/LOAD.TEX').write_bytes(indices)
(ROOT/'saturn/cd/LOAD.PAL').write_bytes(struct.pack('>256H',*words))
preview=Image.new('RGB',(320,224));preview.putdata([((words[i]&31)<<3,((words[i]>>5)&31)<<3,((words[i]>>10)&31)<<3) for i in indices])
preview.save(ROOT/'assets/loading/rygar_loading_320x224.png')
print('Prepared loading artwork: 320x224, 256 colours, 72192 bytes, boot-only scratch VRAM')
