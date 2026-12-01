# Builder validation

Target: Rygar Saturn **RC1**. Date: **2026-12-01**.

RC1 changes the release designation only; the validated game code and media
are unchanged.

## Clean construction

Built in a fresh source-only directory, from a user-supplied `rygar.zip`.
No existing generated C, ROM extraction, audio recordings or CD files were
copied into the build. The constructor regenerated all of them locally.

All **33 reference hashes** matched: the three native C execution files,
effects/music/pause metadata, VDP1/VDP2 graphics including the three bezels,
loading/pause artwork, Spanish glyphs, the SCSP bank and all 16 CD-Audio tracks.
The 19,285 instruction starts use the existing optimized placement:
8,457 hot instructions and 10,842 cold instructions, including 14 shared copies.

The result contains one CUE and 17 BINs. The archive passed CRC checking;
all 18 disc-file SHA-256 values match BUILD.json. Generated code is SH-2
native code; MAME is used only while generating audio on the build machine.

## Emulator smoke test of the actual output

Mednafen NTSC, SH-2 cache **Full**, 45 seconds of wall time:

- Boot, console title and automatic original arcade demo passed.
- 1,375 measured updates / 1,375 VBlanks; no missed refreshes.
- Worst measured frame work: 11.2048 ms; conservative free CPU: 5.3524 ms.
- Native execution error, music error, effect error and music queue overflow: 0.
- Resident PCM integrity after the run: 487,012 bytes, 0 differences.

These are results of the title/demo test, not a new complete playthrough or
a guarantee about every possible scene. The newly built image still needs
physical verification on Saturn.

## Memory and dependencies

Conservative dynamic HWRAM remaining after reserving a 32 KiB stack:
137,740 bytes. Reserved LWRAM audio work area: 128 KiB. Link memory guard passed.

Tested environment:

- Python 3, NumPy 2.3.5, Pillow 12.1.1.
- MAME 0.285 with Lua audio capture; FFmpeg for offline resampling.
- libyaul 6012f79f237773378c8014e70d8998ad95a38d98; sh-elf-gcc 14.2.0.
- Linux; source directory and installed SDK reside on paths containing spaces.

Five source-only tests passed: instruction metadata, command coverage,
help without ROM/SDK, invalid ROM rejection, and publication exclusion rules.
The export allowlist excludes ROMs, extracted/generated code, recordings,
BIOS, build products and generated disc images.
