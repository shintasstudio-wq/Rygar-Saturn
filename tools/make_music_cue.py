#!/usr/bin/env python3
"""Append prepared CD-DA tracks to a Saturn data-disc cue sheet."""
import hashlib,json,sys,shutil,wave
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
cue=Path(sys.argv[1]);m=json.loads((ROOT/'extracted/audio/cdda/manifest.json').read_text());tracks=sorted(m['tracks'],key=lambda t:int(t['command'],16))
if [int(t['command'],16) for t in tracks]!=list(range(0x30,0x40)):raise SystemExit('Expected all 16 music commands')
data=cue.with_suffix('.bin');tmp=data.with_suffix('.bin.tmp');shutil.copy2(cue.with_suffix('.iso'),tmp);tmp.replace(data)
base=f'FILE "{cue.stem}.bin" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n'
for number,t in enumerate(tracks,2):
 source=ROOT/'extracted/audio/cdda'/t['file']
 if hashlib.sha256(source.read_bytes()).hexdigest()!=t['output_sha256']:raise SystemExit('Audio hash mismatch')
 target=cue.parent/Path(t['file']).with_suffix('.bin').name;temporary=target.with_suffix('.bin.tmp')
 with wave.open(str(source),'rb') as wav:
  if (wav.getframerate(),wav.getnchannels(),wav.getsampwidth())!=(44100,2,2):raise SystemExit('Invalid CD audio format')
  payload=wav.readframes(wav.getnframes())
  if len(payload)!=t['sectors']*2352:raise SystemExit('CD sector alignment mismatch')
  temporary.write_bytes(payload)
 temporary.replace(target)
 base+=f'FILE "{target.name}" BINARY\n  TRACK {number:02d} AUDIO\n    PREGAP 00:02:00\n    INDEX 01 00:00:00\n'
cue.write_text(base)
