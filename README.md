# Rygar-Saturn

Build the Rygar arcade port for Sega Saturn from your own original ROM set.
The result is a **CUE + 17 BIN** disc suitable for Fenrir, with native SH-2
logic, VDP1/VDP2 graphics, CD-Audio music and SCSP effects.

[Instrucciones en castellano](README.es.md)

This builder targets **RC1**. It preserves the console title/options,
English/Spanish text, pause, original demo, optional three bezels, and internal
Saturn memory settings. Start continues at the game-over countdown without
pausing; a fresh Start can pause after play resumes.

## Self-contained desktop applications

Get the complete Windows EXE or Linux AppImage from [Releases](https://github.com/shintasstudio-wq/Rygar-Saturn/releases).
All build tools are included. Supply only your own **Rygar (US set 1)** ZIP;
no separate Python, MAME, SDK, WSL or FUSE installation is required.
The application opens a local browser interface and works offline.

See [desktop instructions](desktop/README.md). Recommended: x86-64 CPU,
8 GB RAM and 4 GB free disk space. Software-only construction can take a while.

The requirements below apply to **building from source**, not to the desktop downloads.

## What you need

- Your own `rygar.zip`: **Rygar (US set 1)**, MAME short name `rygar`.
  Other revisions/bootlegs are rejected. The 18 required ROM members are
  listed with size, CRC32 and SHA-1 in [ROMS.md](ROMS.md).
  Extra members in a merged archive are ignored.
- Linux with Python 3.11 or newer, Bash, Make, ripgrep, FFmpeg and xorrisofs.
  Windows users can use a Linux installation in WSL; native Windows/macOS builds
  are not tested.
- [MAME 0.285](https://github.com/mamedev/mame/releases/tag/mame0285), built with
  Lua scripting support. It is used **offline while building** to render audio
  from the supplied sound ROMs. No arcade CPU interpreter runs on the Saturn.
- A working [libyaul Saturn SDK](https://github.com/yaul-org/libyaul/tree/6012f79f237773378c8014e70d8998ad95a38d98),
  including its SH-2 compiler and disc-image tools. The tested SDK uses libyaul
  commit `6012f79f237773378c8014e70d8998ad95a38d98` and `sh-elf-gcc 14.2.0`.
  The SDK/toolchain must be installed separately; this repository does not
  install system packages or download executable tools.

No ROMs, Saturn BIOS files, generated game code, captured music/effects, or ready-made
game discs are included. Building a disc does not require a Saturn BIOS.

## Build

Download this repository or clone it, then open a terminal in its folder:

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
python build.py /path/to/rygar.zip --sdk /path/to/saturn-sdk
```

If MAME is not found automatically, add `--mame /path/to/mame`.
`--sdk` defaults to `$RYGAR_SDK_ROOT`, or `~/saturn-sdk` if unset.

The first run regenerates all game code, graphics and audio; audio rendering
can take several minutes. Later runs reuse locally cached recordings only
when their inputs and hashes match. Source and SDK paths may contain spaces;
the compiler's working directory is created separately under `/tmp`.

Output:

```text
output/Rygar-Saturn-Fenrir.zip
output/rygar_console.cue
output/rygar_console.bin
output/rygar_command30.bin … rygar_command3f.bin
output/BUILD.json
```

Extract **all** files from the ZIP into the same folder and load
`rygar_console.cue` in Fenrir. The 16 audio BINs must remain alongside the data
BIN. Do not copy just the data BIN.

Useful commands:

```sh
python build.py unused.zip --check --sdk /path/to/saturn-sdk
python build.py /path/to/rygar.zip --prepare-only
python build.py /path/to/rygar.zip --jobs 2 --output /path/to/disc
```

`--check` does not read/copy a ROM or retain build artifacts. `--prepare-only`
regenerates and verifies resources without needing the SH-2 SDK.

## On Saturn

- D-pad: move. A: attack. B/C: jump. Start: pause/resume during active play.
- Title: Start / Options. Options: difficulty, 2–5 lives, English/Spanish,
  Bezel On/Off. B returns. Settings and bezel design use internal backup memory.
- L/R: select one of three bezel designs during play or pause, when enabled.
- Hold L+R and press Start on the title for an invincible game.
- NTSC output: 320×224; original 256×224 playfield remains centered and uncropped.

## How it works

`build.py` validates/extracts the ROMs, translates the audited 19,285 instruction
starts to C, regenerates the hot/cold native placement, converts graphics,
renders the original sound commands using MAME, prepares CD-Audio and SCSP PCM,
then compiles the port for SH-2 and packages the disc. Recompilation is offline;
unknown execution addresses stop with an error and have no interpreter fallback.

Only instruction addresses, control-flow metadata and resource hashes are
published. `engine/generated/`, `extracted/`, private `rygar.zip`, built discs
and `output/` are excluded from publication. Additional loading/pause artwork
and the three cropped bezel side designs are included; complete gameplay
screenshots are not used as build inputs.

The builder requires generated native code and media to match the tested
reference hashes before compiling. This also detects dependency changes that
alter graphics or audio. Do not remove the check to hide an incomplete build.

## Validation and limits

See [VALIDATION.md](VALIDATION.md) for the actual clean-build results.
The base port has been tested on an NTSC Saturn. This builder itself is
validated on Linux and Mednafen with full SH-2 cache; physical testing of the
newly generated image remains a separate check.

Music command 3C retains the port's provisional full-reference repeat.
No claim is made that every game scene has identical CPU headroom.

Original Rygar game/audio and cabinet artwork belong to their respective
rights holders. This is an unofficial fan port, not a Tecmo/Sega product.
MAME and libyaul remain separate projects under their own licenses.
