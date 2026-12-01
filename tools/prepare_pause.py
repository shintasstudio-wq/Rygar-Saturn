#!/usr/bin/env python3
"""Encode the approved PAUSE artwork as a 16-colour Saturn sprite."""
from pathlib import Path
import numpy as np
from PIL import Image
ROOT=Path(__file__).resolve().parents[1]
a=np.array(Image.open(ROOT/'previews/console_pause_v1/pause_banner_160x48.png').convert('RGBA'))
mask=a[:,:,3]>127
colors=[];indices=np.zeros(mask.shape,dtype=np.uint8)
for y,x in zip(*np.where(mask)):
 rgb=tuple(int(v)>>3 for v in a[y,x,:3])
 if rgb not in colors:colors.append(rgb)
 indices[y,x]=colors.index(rgb)+1
assert len(colors)<=15
packed=((indices[:,::2]<<4)|indices[:,1::2]).tobytes()
(ROOT/'saturn/cd/PAUSE.TEX').write_bytes(packed)
values=[0]+[0x8000|r|(g<<5)|(b<<10) for r,g,b in colors]
values+= [0]*(16-len(values))
(ROOT/'saturn/pause_art.h').write_text('/* Approved artwork, encoded by prepare_pause.py. */\n#ifndef RYGAR_PAUSE_ART_H\n#define RYGAR_PAUSE_ART_H\n#define PAUSE_BYTES 3840U\nstatic const uint16_t pause_palette[16]={'+','.join(hex(v) for v in values)+'};\n#endif\n')
print('PAUSE sprite:',len(packed),'bytes;',len(colors),'visible colours')
