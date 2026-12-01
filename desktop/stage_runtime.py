#!/usr/bin/env python3
"""Assemble the isolated Linux build appliance from a verified local SDK.

No game ROM, generated game C, captured audio or disc image is copied.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT=Path(__file__).resolve().parents[1]
ap=argparse.ArgumentParser();ap.add_argument('--work',type=Path,required=True);ap.add_argument('--sdk',type=Path,required=True);args=ap.parse_args()
work=args.work.resolve();guest=work/'guest';guest.mkdir(parents=True,exist_ok=True)
for name,target in [('bin','usr/bin'),('sbin','usr/sbin'),('lib','usr/lib'),('lib64','usr/lib64')]:
 (guest/target).mkdir(parents=True,exist_ok=True)
 if not (guest/name).exists():(guest/name).symlink_to(target)
for p in ['dev','proc','sys','tmp','run','etc','root','opt/sdk','app','result','upload','licenses']:(guest/p).mkdir(parents=True,exist_ok=True)
seen=set();origins={}
def elf64(path):
 try:
  with path.open('rb') as f:h=f.read(20)
  return h[:5]==b'\x7fELF\x02' and h[18:20]==b'\x3e\x00'
 except OSError:return False

def copy(source,dest=None):
 source=Path(source);dest=guest/(str(dest).lstrip('/') if dest is not None else str(source).lstrip('/'))
 key=(str(source),str(dest))
 if key in seen:return
 seen.add(key)
 dest.parent.mkdir(parents=True,exist_ok=True)
 shutil.copyfile(source.resolve(),dest);shutil.copymode(source.resolve(),dest)
 origins[str(dest.relative_to(guest))]=str(source)
 if elf64(source):
  # Strip only the disposable copies, never the installed tools.
  subprocess.run(['strip','--strip-unneeded',str(dest)],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,check=False)
  deps=subprocess.run(['ldd',str(source.resolve())],capture_output=True,text=True).stdout
  for path in re.findall(r'(?:=>\s+|^\s*)(/[^\s]+)',deps,re.M):copy(path)

copy('/usr/bin/busybox','/usr/bin/busybox')
for cmd in ['sh','mount','umount','mkdir','mknod','ifconfig','route','insmod','poweroff','sleep','cat','hostname','ln','ls']:
 p=guest/'usr/bin'/cmd
 if not p.exists():p.symlink_to('busybox')
for cmd in ['python3','python3.14','bash','make','rg','ffmpeg','xorrisofs','env','uname','date','basename','dirname','cp','mv','rm','cmp','find','sort','tr','sed','awk','grep','head','tail','wc','cut','mktemp','dd','stat','readlink','realpath','touch','chmod','od','expr','tee','true','false']:
 source=shutil.which(cmd)
 if not source:raise SystemExit('Missing host tool: '+cmd)
 copy(source,'/usr/bin/'+cmd)
# MAME is used only while generating original-ROM audio, never shipped with ROMs.
copy('/usr/games/mame','/usr/games/mame')
for n in ['plugins','fonts','keymaps']:
 shutil.copytree(Path('/usr/share/games/mame')/n,guest/'usr/share/games/mame'/n,dirs_exist_ok=True)
shutil.copytree('/etc/fonts',guest/'etc/fonts',dirs_exist_ok=True,symlinks=False)
shutil.copytree('/usr/share/fontconfig',guest/'usr/share/fontconfig',dirs_exist_ok=True)
f=guest/'usr/share/fonts/truetype/dejavu/DejaVuSans.ttf';f.parent.mkdir(parents=True,exist_ok=True);shutil.copy2('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',f)
shutil.copytree('/usr/lib/python3.14',guest/'usr/lib/python3.14',dirs_exist_ok=True,ignore=shutil.ignore_patterns('__pycache__','test','tests','idlelib','turtledemo','ensurepip','tkinter'))
for module in ['numpy','PIL']:
 spec=__import__(module);folder=Path(spec.__path__[0]);shutil.copytree(folder,guest/'usr/lib/python3/dist-packages'/module,dirs_exist_ok=True,ignore=shutil.ignore_patterns('__pycache__','tests','test','testing','*.pyi'))
for lib in list((guest/'usr/lib/python3.14').rglob('*.so'))+list((guest/'usr/lib/python3/dist-packages').rglob('*.so')):
 # Look up dependencies using the original host path.
 source=Path('/')/lib.relative_to(guest)
 if source.exists():
  deps=subprocess.run(['ldd',str(source)],capture_output=True,text=True).stdout
  for path in re.findall(r'(?:=>\s+|^\s*)(/[^\s]+)',deps,re.M):copy(path)
sdk=args.sdk.resolve()
for folder in ['include','lib','share','sh-elf/include','sh-elf/lib']:
 shutil.copytree(sdk/folder,guest/'opt/sdk'/folder,dirs_exist_ok=True,symlinks=False,ignore=shutil.ignore_patterns('*.la','*.pyc','__pycache__'))
for f in (sdk/'bin').iterdir():
 if f.name in ['sh-elf-c++','sh-elf-g++','sh-elf-lto-dump'] or 'gcov' in f.name:continue
 copy(f,'/opt/sdk/bin/'+f.name)
for f in (sdk/'sh-elf/bin').iterdir():copy(f,'/opt/sdk/sh-elf/bin/'+f.name)
for n in ['cc1','collect2','liblto_plugin.so','lto-wrapper','lto1']:
 f=sdk/'libexec/gcc/sh-elf/14.2.0'/n;copy(f,'/opt/sdk/libexec/gcc/sh-elf/14.2.0/'+n)
# SDK lib contains libgcc/specs in a nested GCC directory as well.
# Publish only the source/artwork allowlist from the repository.
sys.path.insert(0,str(ROOT/'tools'))
from export_source import public_files
for f in public_files():
 dest=guest/'app'/f.relative_to(ROOT);dest.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(f,dest)
for n in ['server.py','index.html']:
 shutil.copy2(ROOT/'desktop'/n,guest/'app'/n)
module=Path('/lib/modules/7.0.0-44-generic/kernel/drivers/net/ethernet/intel/e1000/e1000.ko.zst')
with (guest/'e1000.ko').open('wb') as out:subprocess.run(['zstd','-dc',str(module)],stdout=out,check=True)
(guest/'etc/passwd').write_text('root:x:0:0:Rygar Builder:/root:/bin/sh\n')
(guest/'etc/group').write_text('root:x:0:\n')
(guest/'etc/nsswitch.conf').write_text('hosts: files\npasswd: files\ngroup: files\n')
(guest/'etc/hosts').write_text('127.0.0.1 localhost\n')
(guest/'init').write_text('''#!/bin/sh
export PATH=/usr/bin:/usr/sbin:/opt/sdk/bin
export HOME=/root LANG=C.UTF-8 LC_ALL=C.UTF-8
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
mkdir -p /dev/pts /tmp /run
mount -t devpts devpts /dev/pts
hostname rygar-builder
insmod /e1000.ko
ifconfig lo 127.0.0.1 up
ifconfig eth0 10.0.2.15 netmask 255.255.255.0 up
route add default gw 10.0.2.2
export PYTHONUNBUFFERED=1 PYTHONDONTWRITEBYTECODE=1
/usr/bin/python3 /app/server.py
poweroff -f
''')
(guest/'init').chmod(0o755)
# Include every copied package's distribution copyright notices.
packages={}
for source in set(origins.values()):
 p=subprocess.run(['dpkg-query','-S',source],capture_output=True,text=True)
 for line in p.stdout.splitlines():
  package=line.split(': ',1)[0].split(':')[0]
  if package and '/' not in package:
   info=subprocess.run(['dpkg-query','-W','-f=${Version}\t${source:Package}\t${source:Version}',package],capture_output=True,text=True).stdout
   packages[package]=info
   copyright=Path('/usr/share/doc')/package/'copyright'
   if copyright.exists():shutil.copy2(copyright,guest/'licenses'/(package+'.copyright'))
shutil.copytree('/usr/share/common-licenses',guest/'licenses/common',dirs_exist_ok=True)
shutil.copy2(sdk/'libyaul/LICENSE',guest/'licenses/libyaul.LICENSE')
(work/'runtime-origins.json').write_text(json.dumps(origins,indent=2)+'\n')
(guest/'licenses/PACKAGES.json').write_text(json.dumps(packages,indent=2)+'\n')
print('Staged offline appliance:',guest,flush=True)
print('Guest file bytes:',sum(p.stat().st_size for p in guest.rglob('*') if p.is_file()),flush=True)
