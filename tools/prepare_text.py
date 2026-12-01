#!/usr/bin/env python3
"""Prepare Spanish glyphs from Rygar's original bitmap font."""
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
b=(ROOT/'extracted/txtiles.bin').read_bytes()
def glyph(ch):
 d=b[ord(ch)*32:(ord(ch)+1)*32];return [[(d[y*4+x//2]>>(4 if x%2==0 else 0))&15 for x in range(8)] for y in range(8)]
def pack(p):return bytes((p[y][x]<<4)|p[y][x+1] for y in range(8) for x in range(0,8,2))
extra=[]
for ch in 'AEIOUN':
 p=glyph(ch);q=[[0]*8 for _ in range(8)];ink=max(set(v for row in p for v in row if v),key=lambda v:sum(row.count(v) for row in p))
 for y,source in enumerate([0,1,2,4,5,6],2):q[y]=p[source][:]
 if ch=='N':
  for x,y in [(2,1),(3,0),(4,1),(5,0)]:q[y][x]=ink
 else:q[0][5]=q[1][4]=ink
 extra.append(pack(q))
for ch in '?!':extra.append(pack([row[::-1] for row in glyph(ch)[::-1]]))
for ch in 'FIN':
 p=glyph(ch);big=[[p[y//2][x//2] for x in range(16)] for y in range(16)]
 for y in range(2):
  for x in range(2):extra.append(pack([row[x*8:x*8+8] for row in big[y*8:y*8+8]]))
assert len(extra)==20
(ROOT/'saturn/cd/LATIN.CHR').write_bytes(b''.join(extra))
print('Prepared 20 Spanish/FIN tiles: 640 bytes of free VDP2 VRAM')
