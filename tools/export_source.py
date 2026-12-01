#!/usr/bin/env python3
"""Export only the publication allowlist; never export private build inputs."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]
GENERATED_HEADERS = {'effects_table.h', 'music_tracks.h', 'pause_art.h'}


def public_files():
    paths = [ROOT / n for n in ('README.md', 'README.es.md', 'VALIDATION.md', 'ROMS.md', '.gitignore', '.gitattributes', 'requirements.txt', 'build.py', 'build.sh')]
    for folder, suffixes in [('engine', {'.c', '.h'}), ('saturn', {'.c', '.h', '.ld', '.specs'}), ('recomp', {'.py'}), ('tools', {'.py', '.sh', '.lua'}), ('tests', {'.py'}), ('desktop', {'.py', '.c', '.html', '.md', '.patch'})]:
        paths += [p for p in (ROOT / folder).iterdir() if p.is_file() and p.suffix in suffixes and p.name not in GENERATED_HEADERS]
    paths += [ROOT / 'saturn/Makefile', ROOT / 'reference/rygar.xml']
    paths += list((ROOT / 'reference').glob('*.json'))
    paths += list((ROOT / 'reference/logic').glob('*.json'))
    paths += [ROOT / f'assets/bezel/source_{n}.png' for n in 'abc']
    paths += [ROOT / 'assets/loading/rygar_loading_source.png', ROOT / 'previews/console_pause_v1/pause_banner_160x48.png']
    paths += list((ROOT / '.github/workflows').glob('*.yml'))
    paths = sorted(set(paths))
    for p in paths:
        if not p.is_file() or p.is_symlink():
            raise ValueError(f'Missing or linked publication file: {p.relative_to(ROOT)}')
    return paths


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('output', type=Path)
    args = ap.parse_args()
    paths = public_files()
    manifest = {str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest() for p in paths}
    target = args.output.resolve()
    target.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as z:
        for p in paths:
            z.write(p, str(p.relative_to(ROOT)))
        z.writestr('SOURCE_MANIFEST.json', json.dumps(manifest, indent=2) + '\n')
    print(f'{len(paths)} source/artwork files exported: {target}')


if __name__ == '__main__':
    main()
