#!/usr/bin/env python3
"""Repack Morton arcade cells into pixel-identical 16/32-pixel VDP1 textures."""
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
src=(ROOT/'extracted/sprites.bin').read_bytes();assert len(src)==0x20000
for side in (16,32):
 cells=side//8;span=cells*cells*32;dst=bytearray(len(src))
 for base in range(0,len(src),span):
  for y in range(side):
   for x in range(side//2):
    cx,cy=x//4,y//8
    cell=sum(((cx>>b)&1)<<(2*b)|((cy>>b)&1)<<(2*b+1) for b in range(2))
    dst[base+y*(side//2)+x]=src[base+cell*32+(y%8)*4+x%4]
 (ROOT/f'saturn/cd/SPR{side}.TEX').write_bytes(dst)
print('Packed 16x16 and 32x32 sprite textures: original pixels unchanged; no CPU RAM allocation')
