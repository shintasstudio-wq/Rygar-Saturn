#!/usr/bin/env python3
"""Compile the three approved bezel designs into resident VDP2 character data."""
import json,struct
from pathlib import Path
from PIL import Image
ROOT=Path(__file__).resolve().parents[1];folder=ROOT/'assets/bezel';chars=bytearray();palettes=bytearray()
# Each approved mockup has a different inner-edge position. Compile only its
# artwork columns; none of the mockup's repainted game image enters the port.
for name,left,right in [('a',165,1334),('b',183,1317),('c',197,1302)]:
 atlas=Image.open(folder/f'source_{name}.png').convert('RGB')
 assert atlas.size==(64,224)
 indexed=atlas.quantize(colors=255,method=Image.Quantize.MEDIANCUT,dither=Image.Dither.NONE)
 # Zero is transparent in the empty central tiles. Even black border pixels
 # use a nonzero index and are therefore opaque over the arcade back colour.
 indices=bytes(i+1 for i in indexed.tobytes());rgb=indexed.getpalette();words=[0]+[0x8000|(rgb[i*3]>>3)|((rgb[i*3+1]>>3)<<5)|((rgb[i*3+2]>>3)<<10) for i in range(255)]
 palettes.extend(struct.pack('>256H',*words))
 for ty in range(28):
  for tx in range(8):
   for row in range(8):chars.extend(indices[(ty*8+row)*64+tx*8:(ty*8+row)*64+tx*8+8])
 preview=Image.new('RGB',(64,224));preview.putdata([((words[i]&31)<<3,((words[i]>>5)&31)<<3,((words[i]>>10)&31)<<3) for i in indices]);preview.save(folder/f'bezel_{name}_64x224.png')
assert len(chars)==3*64*224 and len(palettes)==1536
(ROOT/'saturn/cd/BEZEL.CHR').write_bytes(chars);(ROOT/'saturn/cd/BEZEL.PAL').write_bytes(palettes)
(folder/'assets.json').write_text(json.dumps(dict(styles=['A: monsters','B: instructions','C: quiet'],side_width=32,height=224,character_bytes=len(chars),palette_bytes=len(palettes),transparent_index=0,all_art_pixels_opaque=True,persistent_cpu_ram_bytes=0),indent=2)+'\n')
print('Compiled three 32x224 bezel pairs; VDP2-resident characters and palettes')
