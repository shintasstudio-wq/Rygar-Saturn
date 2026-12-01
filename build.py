#!/usr/bin/env python3
"""Build Rygar Saturn locally from an independently supplied original ROM ZIP."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parent
PYTHON = sys.executable


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(*command, env=None):
    subprocess.run([str(x) for x in command], cwd=ROOT, env=env, check=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('rom', type=Path, help='Original MAME rygar.zip (US set 1)')
    ap.add_argument('--sdk', type=Path, default=Path(os.environ.get('RYGAR_SDK_ROOT', str(Path.home() / 'saturn-sdk'))))
    ap.add_argument('--mame', default=shutil.which('mame') or '/usr/games/mame')
    ap.add_argument('--jobs', type=int, default=3, choices=range(1, 17))
    ap.add_argument('--output', type=Path, default=ROOT / 'output')
    ap.add_argument('--prepare-only', action='store_true', help='Regenerate code, graphics and audio without compiling SH-2')
    ap.add_argument('--check', action='store_true', help='Check dependencies without reading or copying the ROM')
    args = ap.parse_args()
    sdk = args.sdk.absolute()
    if not args.rom.is_file() and not args.check:
        ap.error(f'ROM ZIP not found: {args.rom}')
    missing = [n for n in ('numpy', 'PIL') if importlib.util.find_spec(n) is None]
    missing += [n for n in ('ffmpeg', 'make', 'rg', 'xorrisofs') if not shutil.which(n)]
    if not Path(args.mame).is_file() and not shutil.which(args.mame):
        missing.append('MAME (use --mame /path/to/mame)')
    if not args.prepare_only:
        for n in ('bin/sh-elf-gcc', 'bin/sh-elf-objcopy', 'share/build.pre.mk', 'share/build.post.iso-cue.mk'):
            if not (sdk / n).exists():
                missing.append(f'libyaul SDK: {n} (use --sdk /path/to/sdk)')
    if missing:
        ap.error('Missing dependencies:\n  ' + '\n  '.join(missing))
    mame = shutil.which(args.mame) or str(Path(args.mame).absolute())
    version = subprocess.check_output([mame, '-version'], text=True).strip()
    print(f'MAME: {version}', flush=True)
    if not version.startswith('0.285 '):
        ap.error('This recipe is validated with MAME 0.285. Select it with --mame.')
    if not args.prepare_only:
        # Exercise compiler, assembler and linker together before asking the
        # user to wait for audio rendering. Keep the probe entirely temporary.
        with tempfile.TemporaryDirectory(prefix='rygar-sdk-probe-') as td:
            probe=subprocess.run([str(sdk/'bin/sh-elf-gcc'),'-fno-lto','-m2','-mb','-nostdlib','-x','c','-','-o',str(Path(td)/'probe.elf')],input='int main(void){return 0;}\n',text=True,capture_output=True)
            if probe.returncode:
                raise SystemExit('The bundled SH-2 toolchain is incomplete or cannot run:\n'+probe.stderr)
    if args.check:
        print('Dependencies and SH-2 tools OK. No ROM copied or build artifacts retained.')
        return
    # The original ROM remains private and is never part of the repository.
    source = args.rom.resolve()
    target = ROOT / 'rygar.zip'
    if source != target:
        shutil.copyfile(source, target)
    run(PYTHON, 'tools/extract_roms.py', target)
    (ROOT / 'engine/generated').mkdir(parents=True, exist_ok=True)
    (ROOT / 'saturn/cd').mkdir(parents=True, exist_ok=True)
    print('Generating native code from the supplied program ROM...', flush=True)
    run(PYTHON, 'recomp/recompile.py', 'reference/logic/instruction_starts.json')
    run(PYTHON, 'tools/repartition_native.py')
    for tool in ('make_saturn_video', 'prepare_sprite_quads', 'prepare_bezel', 'prepare_loading', 'prepare_text', 'prepare_pause'):
        run(PYTHON, f'tools/{tool}.py')
    env = dict(os.environ, RYGAR_MAME=mame)
    plan = json.loads((ROOT / 'reference/audio_recipe.json').read_text())
    for batch in plan:
        folder = ROOT / 'extracted/audio' / batch['folder']
        folder.mkdir(parents=True, exist_ok=True)
        signature = dict(recipe=batch, mame=version, capture_sha256=digest(ROOT / 'tools/capture_audio.lua'),
                         capture_driver_sha256=digest(ROOT / 'tools/capture_audio_commands.py'),
                         sound_rom=digest(ROOT / 'extracted/soundcpu.bin'), adpcm_rom=digest(ROOT / 'extracted/adpcm.bin'))
        stamp = folder / 'complete.json'
        valid = False
        if stamp.exists():
            previous = json.loads(stamp.read_text())
            valid = previous.get('inputs') == signature and all((folder / f).is_file() and digest(folder / f) == h for f, h in previous.get('files', {}).items()) and len(previous.get('files', {})) == len(batch['commands']) * 2
        if valid:
            print(f"Reusing verified local audio: {batch['folder']}", flush=True)
            continue
        print(f"Rendering audio from ROM: {batch['folder']}...", flush=True)
        durations = folder / 'capture-durations.json'
        durations.write_text(json.dumps(batch.get('seconds_by_command', {})))
        run(PYTHON, 'tools/capture_audio_commands.py', '--commands', *batch['commands'], '--seconds', batch['seconds'], '--durations', durations, '--jobs', args.jobs, '--out', folder, '--wav', env=env)
        files = {f'command{c}.{ext}': digest(folder / f'command{c}.{ext}') for c in batch['commands'] for ext in ('wav', 'events')}
        stamp.write_text(json.dumps(dict(inputs=signature, files=files), indent=2) + '\n')
    run(PYTHON, 'tools/prepare_music.py')
    run(PYTHON, 'tools/prepare_effects.py')
    expected = json.loads((ROOT / 'reference/expected_generated.json').read_text())
    mismatches = [n for n, h in expected.items() if not (ROOT / n).is_file() or digest(ROOT / n) != h]
    if mismatches:
        raise SystemExit('Generated resources differ from the tested port:\n  ' + '\n  '.join(mismatches) + '\nCheck the documented dependency versions. No disc has been published.')
    if args.prepare_only:
        print('Code, graphics and audio regenerated and verified. No SH-2 build requested.')
        return
    # libyaul requires SDK/build paths without spaces. Keep this isolated from
    # the user's source tree and never remove an existing SDK installation.
    key = hashlib.sha256(str(ROOT).encode()).hexdigest()[:12]
    work = Path(tempfile.gettempdir()) / f'rygar-builder-{key}'
    work.mkdir(exist_ok=True)
    link = work / 'sdk'
    if link.is_symlink():
        if link.resolve() != sdk.resolve():
            link.unlink()
    if not link.exists():
        link.symlink_to(sdk, target_is_directory=True)
    build_env = dict(env, RYGAR_SDK_ROOT=str(link), RYGAR_BUILD_DIR=str(work / 'build'),
                     RYGAR_CONSOLE_TEST='0', RYGAR_MUSIC_TEST='0', RYGAR_SPLIT_COMMANDS='1', EXTRA_CFLAGS='')
    run('bash', 'tools/build_saturn.sh', 'native-console', f'-j{args.jobs}', env=build_env)
    output = args.output.resolve()
    # Never overwrite unrelated user files or publish anything from the source
    # tree except the exact files referenced by the freshly built CUE.
    output.mkdir(parents=True, exist_ok=True)
    import re
    cue = ROOT / 'saturn/rygar_console.cue'
    names = re.findall(r'^FILE "([^"]+)" BINARY', cue.read_text(), re.M)
    assert len(names) == 17 and all(Path(n).name == n and n.endswith('.bin') for n in names)
    for name in ['rygar_console.cue', *names]:
        origin, dest = ROOT / 'saturn' / name, output / name
        if origin.resolve() != dest:
            shutil.copyfile(origin, dest)
    report = dict(version='RC1', rom_set='rygar', mame=version,
                  files={n: digest(output / n) for n in ['rygar_console.cue', *names]})
    (output / 'BUILD.json').write_text(json.dumps(report, indent=2) + '\n')
    archive = output / 'Rygar-Saturn-Fenrir.zip'
    temporary = output / 'Rygar-Saturn-Fenrir.zip.tmp'
    with zipfile.ZipFile(temporary, 'w', zipfile.ZIP_DEFLATED) as z:
        for name in ['rygar_console.cue', *names, 'BUILD.json']:
            z.write(output / name, name)
    temporary.replace(archive)
    print(f'\nReady: {archive}\nExtract all files together and load rygar_console.cue in Fenrir.')


if __name__ == '__main__':
    try:
        main()
    except subprocess.CalledProcessError as e:
        raise SystemExit(f'Build stopped: {e.cmd[0]} returned {e.returncode}. No final package was created.')
