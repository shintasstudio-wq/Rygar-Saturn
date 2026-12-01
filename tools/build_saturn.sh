#!/bin/bash
# Build in /tmp because libyaul requires paths without spaces.
set -euo pipefail
PROJ="$(cd "$(dirname "$0")/.." && pwd)"
export YAUL_INSTALL_ROOT="${RYGAR_SDK_ROOT:-$HOME/saturn-sdk}"
export YAUL_PROG_SH_PREFIX=
export YAUL_ARCH_SH_PREFIX=sh-elf
export YAUL_ARCH_M68K_PREFIX=m68k-elf
export YAUL_BUILD=build
export YAUL_OPTION_MALLOC_IMPL=tlsf
export SILENT=1 NOCOLOR=1 DEBUG_RELEASE=1
export MAKE_ISO_XORRISOFS=/usr/bin/xorrisofs
export PATH="$YAUL_INSTALL_ROOT/bin:$PATH"
python3 "$PROJ/tools/make_saturn_video.py"
python3 "$PROJ/tools/prepare_sprite_quads.py"
NATIVE=0
MUSIC=0
EFFECTS=0
CONSOLE=0
PROGRAM=rygar_video
SCENARIO=
FIXTURE_CFLAGS=
if [ "${1:-}" = native-console ]; then
    CONSOLE=1; shift; set -- native-audio "$@"
fi
if [ "${1:-}" = native-audio ]; then
    EFFECTS=1; shift; set -- native-music "$@"
elif [ "${1:-}" = native-audio-play ]; then
    EFFECTS=1; shift; set -- native-music-play "$@"
fi
if [ "${1:-}" = native-music-play ]; then
    MUSIC=1; shift; set -- native-play "$@"
fi
if [ "${1:-}" = native-music ]; then
    NATIVE=1; MUSIC=1; PROGRAM=rygar_music; if [ "$EFFECTS" = 1 ]; then PROGRAM=rygar_audio; fi; if [ "$CONSOLE" = 1 ]; then PROGRAM=rygar_console; fi; shift
elif [ "${1:-}" = native-play ]; then
    NATIVE=1; PROGRAM=rygar_native_play; if [ "$MUSIC" = 1 ]; then PROGRAM=rygar_music_play; fi; if [ "$EFFECTS" = 1 ]; then PROGRAM=rygar_audio_play; fi; SCENARIO="${2:?native-play requires a reference scenario}"; shift 2
    read -r INPUT_SIZE INPUT_CYCLES INPUT_ROUND < <(python3 - "$PROJ" "$SCENARIO" <<'PYSCENE'
import sys,json,hashlib
from pathlib import Path
root=Path(sys.argv[1]);name=sys.argv[2]
if not name.replace('_','').isalnum():raise SystemExit('Invalid scenario name')
meta=json.loads((root/'extracted/logic'/f'{name}.json').read_text())
data=(root/'extracted/logic'/f'{name}_inputs.bin').read_bytes()
if hashlib.sha256(data).hexdigest()!=meta['input_tape_sha256']:raise SystemExit('Input tape hash mismatch')
print(len(data),int(meta['target_cycles']),int(meta.get('test_start_round',0)))
PYSCENE
)
    FIXTURE_CFLAGS="-DRYGAR_TEST_INPUTS"
elif [ "${1:-}" = native ]; then NATIVE=1; PROGRAM=rygar_native; shift; fi
B="${RYGAR_BUILD_DIR:-/tmp/rygar-saturn-build}"
if [ "$NATIVE" = 1 ]; then B="${B}-native"; fi
if [ -n "$SCENARIO" ]; then B="${B}-play"; fi
if [ "$MUSIC" = 1 ]; then B="${B}-music"; fi
if [ "$EFFECTS" = 1 ]; then B="${B}-effects"; fi
if [ "$CONSOLE" = 1 ]; then B="${B}-console"; fi
mkdir -p "$B/cd"
if [ "$CONSOLE" = 1 ]; then
    python3 "$PROJ/tools/prepare_bezel.py"
    python3 "$PROJ/tools/prepare_loading.py"
    python3 "$PROJ/tools/prepare_text.py"
    cp -u "$PROJ/saturn/console.c" "$PROJ/saturn/console.h" "$PROJ/saturn/bezel.c" "$PROJ/saturn/bezel.h" "$PROJ/saturn/settings.c" "$PROJ/saturn/settings.h" "$PROJ/saturn/settings_codec.h" "$PROJ/saturn/text.c" "$PROJ/saturn/text.h" "$PROJ/saturn/pause_art.h" "$PROJ/saturn/playthrough_test.h" "$PROJ/saturn/title_timing.h" "$B/"
    cp -u "$PROJ/saturn/cd/BEZEL.CHR" "$PROJ/saturn/cd/BEZEL.PAL" "$B/cd/"
    cp -u "$PROJ/saturn/cd/PAUSE.TEX" "$B/cd/"
    cp -u "$PROJ/saturn/cd/LATIN.CHR" "$B/cd/"
    cp -u "$PROJ/saturn/cd/LOAD.TEX" "$PROJ/saturn/cd/LOAD.PAL" "$B/cd/"
    printf '#define RYGAR_CONSOLE_TEST %s\n' "${RYGAR_CONSOLE_TEST:-0}" > "$B/console_config.h.next"
    if ! cmp -s "$B/console_config.h.next" "$B/console_config.h"; then
        mv "$B/console_config.h.next" "$B/console_config.h"; rm -f "$B/build/console.o"
    else rm -f "$B/console_config.h.next"; fi
fi
if [ "$EFFECTS" = 1 ]; then
    cp -u "$PROJ/saturn/effects.c" "$PROJ/saturn/effects.h" "$PROJ/saturn/effects_table.h" "$B/"
    cp -u "$PROJ/saturn/cd/SFX.BIN" "$B/cd/"
fi
if [ "$MUSIC" = 1 ]; then
    printf '#define RYGAR_MUSIC_TEST %s\n' "${RYGAR_MUSIC_TEST:-0}" > "$B/music_config.h.next"
    if ! cmp -s "$B/music_config.h.next" "$B/music_config.h"; then
        mv "$B/music_config.h.next" "$B/music_config.h"
        rm -f "$B/build/music.o"
    else rm -f "$B/music_config.h.next"; fi
    cp -u "$PROJ/saturn/music.c" "$PROJ/saturn/music.h" "$PROJ/saturn/music_tracks.h" "$B/"
fi
cp -u "$PROJ/saturn/main.c" "$PROJ/saturn/Makefile" "$PROJ/saturn/resources.h" "$PROJ/saturn/resources.ld" "$PROJ/saturn/rygar.specs" "$B/"
cp -u "$PROJ/saturn/cd/SPR16.TEX" "$PROJ/saturn/cd/SPR32.TEX" "$B/cd/"
cp -u "$PROJ/saturn/cd/SPR.TEX" "$PROJ/saturn/cd/BG.CHR" "$B/cd/"
if [ "$NATIVE" = 1 ]; then
    printf '#define RYGAR_SPLIT_COMMANDS %s\n' "${RYGAR_SPLIT_COMMANDS:-1}" > "$B/render_config.h.next"
    if ! cmp -s "$B/render_config.h.next" "$B/render_config.h"; then
        mv "$B/render_config.h.next" "$B/render_config.h"; rm -f "$B/build/main.o"
    else rm -f "$B/render_config.h.next"; fi
    if [ -n "$SCENARIO" ]; then
        printf '#define RYGAR_TEST_INPUT_BYTES %s\n#define RYGAR_TEST_END_CYCLES %sULL\n#define RYGAR_TEST_START_ROUND %s\n' "$INPUT_SIZE" "$INPUT_CYCLES" "$INPUT_ROUND" > "$B/test_input_config.h.next"
        if ! cmp -s "$B/test_input_config.h.next" "$B/test_input_config.h"; then
            mv "$B/test_input_config.h.next" "$B/test_input_config.h"; rm -f "$B/build/main.o"
        else rm -f "$B/test_input_config.h.next"; fi
    fi
    if [[ "${EXTRA_CFLAGS:-}" == *RYGAR_DIAGNOSTIC_ROUND* ]]; then
        python3 "$PROJ/tools/prepare_stress_round.py" "$B/cd/ROUND.BIN" "${RYGAR_STRESS_ROUND:-8}"
    else rm -f "$B/cd/ROUND.BIN"; fi
    mkdir -p "$B/engine/generated"
    cp -u "$PROJ/engine/z80.h" "$PROJ/engine/memory_inline.h" "$PROJ/engine/video_dirty.h" "$PROJ/engine/exec_context.h" "$PROJ/engine/machine.c" "$B/engine/"
    cp -u "$PROJ/engine/generated/rygar_blocks.c" "$B/engine/generated/"
    for region in rygar_cold.c rygar_dispatch.c; do
        if [ -f "$PROJ/engine/generated/$region" ]; then cp -u "$PROJ/engine/generated/$region" "$B/engine/generated/";
        else rm -f "$B/engine/generated/$region"; fi
    done
    if [ ! -f "$PROJ/engine/generated/rygar_cold.c" ]; then rm -f "$B/cd/COLD.BIN"; fi
    cp -u "$PROJ/extracted/maincpu.bin" "$B/cd/MAIN.BIN"
    if [ -n "$SCENARIO" ]; then cp "$PROJ/extracted/logic/${SCENARIO}_inputs.bin" "$B/cd/INPUT.BIN"; else rm -f "$B/cd/INPUT.BIN"; fi
fi
cd "$B"
# The image depends on generated CD content as well as code.
rm -f "$PROGRAM.iso" "$PROGRAM.cue"
printf '%s\n' "$NATIVE" "$PROGRAM" "$MUSIC $EFFECTS $CONSOLE ${EXTRA_CFLAGS:-} $FIXTURE_CFLAGS" > .build-config.next
if ! cmp -s .build-config.next .build-config; then
    if [ -d build ]; then while IFS= read -r object; do rm -f "$object"; done < <(rg --files build -g '*.o'); fi
    mv .build-config.next .build-config
else rm -f .build-config.next; fi
make CONSOLE="$CONSOLE" EFFECTS="$EFFECTS" MUSIC="$MUSIC" NATIVE="$NATIVE" NATIVE_PROGRAM="$PROGRAM" EXTRA_CFLAGS="${EXTRA_CFLAGS:-} $FIXTURE_CFLAGS" "$@"
if [ "$NATIVE" = 1 ]; then
    python3 "$PROJ/tools/report_saturn_memory.py" "$B/build/$PROGRAM.elf" --out "$PROJ/saturn/${PROGRAM}_memory.json"
fi
cp "$PROGRAM.iso" "$PROJ/saturn/$PROGRAM.iso.tmp"
mv "$PROJ/saturn/$PROGRAM.iso.tmp" "$PROJ/saturn/$PROGRAM.iso"
printf 'FILE "%s.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n' "$PROGRAM" > "$PROJ/saturn/$PROGRAM.cue"
if [ "$MUSIC" = 1 ]; then
    python3 "$PROJ/tools/make_music_cue.py" "$PROJ/saturn/$PROGRAM.cue"
fi
echo "Built $PROJ/saturn/$PROGRAM.cue"
