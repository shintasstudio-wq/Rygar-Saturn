#!/usr/bin/env python3
"""Convert graphics regions supplied by the user; no captured RAM required."""
from pathlib import Path
root=Path(__file__).resolve().parents[1]
out=root/'saturn/cd';out.mkdir(parents=True,exist_ok=True)
(out/'SPR.TEX').write_bytes((root/'extracted/sprites.bin').read_bytes())
(out/'BG.CHR').write_bytes(b''.join((root/'extracted'/f'{n}.bin').read_bytes() for n in ['fgtiles','bgtiles','txtiles']))
