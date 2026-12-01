#!/usr/bin/env python3
"""Rebuild the official AppImage runtime with default extraction, no FUSE needed.

Maintainer command. Supply the verified archives and extracted distro static
libraries under --work as documented in the packaging provenance manifest.
"""
import argparse,hashlib,shutil,subprocess,tarfile
from pathlib import Path
ap=argparse.ArgumentParser();ap.add_argument('--work',type=Path,required=True);a=ap.parse_args();w=a.work.resolve()
archives={'appimage-runtime-source.tar.gz':'4c4f6df4647c9f01f871d7edd3716d8aeeffda9d22ffbebe3fccd95a6ab52c95','squashfuse-0.5.2.tar.gz':'db0238c5981dabbd80ee09ae15387f390091668ca060a7bc38047912491443d3'}
for n,h in archives.items():
 p=w/'downloads'/n
 if hashlib.sha256(p.read_bytes()).hexdigest()!=h:raise SystemExit('Source checksum mismatch: '+n)
 with tarfile.open(p) as t:t.extractall(w,filter='data')
source=w/'type2-runtime-20251108/src/runtime';original=(source/'runtime.c').read_text();old='if (getenv("APPIMAGE_EXTRACT_AND_RUN") != NULL || (arg && strcmp(arg, "appimage-extract-and-run") == 0)) {'
assert original.count(old)==1
patched=w/'runtime-no-fuse.c';patched.write_text(original.replace(old,'if (1) { /* Rygar: extract by default; no FUSE installation required. */'))
deps=w/'appimage-build-deps/usr';shutil.copy2(w/'squashfuse-0.5.2/fuseprivate.h',deps/'include/squashfuse/fuseprivate.h')
cmd=['gcc','-Os','-static-pie','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-DGIT_COMMIT="20251108-rygar-extract-default"','-I'+str(deps/'include'),'-I'+str(deps/'include/fuse3'),'-T',str(source/'data_sections.ld'),str(patched),'-L'+str(deps/'lib/x86_64-linux-gnu'),'-lsquashfuse','-lsquashfuse_ll','-lzstd','-lz','-lfuse3','-llzma','-llz4','-llzo2','-lpthread','-o',str(w/'runtime-no-fuse')]
subprocess.run(cmd,check=True);subprocess.run(['strip','--strip-unneeded',str(w/'runtime-no-fuse')],check=True)
with (w/'runtime-no-fuse').open('r+b') as f:f.seek(8);f.write(b'AI\x02')
(w/'runtime-no-fuse').chmod(0o755)
print('Built standalone extract-by-default AppImage runtime')
