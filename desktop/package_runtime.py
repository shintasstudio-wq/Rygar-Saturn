#!/usr/bin/env python3
"""Package the self-contained Windows/Linux RC1 appliance (no game ROM)."""
import argparse,hashlib,json,os,re,shutil,subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
ap=argparse.ArgumentParser();ap.add_argument('--work',type=Path,required=True);args=ap.parse_args();work=args.work.resolve();guest=work/'guest';app=work/'Rygar-Saturn.AppDir';win=work/'windows';out=ROOT.parent/'dist';out.mkdir(exist_ok=True)
# Deduplicate Ubuntu's multicall coreutils and compiler aliases in the initrd.
for folder in [guest/'usr/bin',guest/'opt/sdk/bin']:
 seen={}
 for f in folder.iterdir():
  if f.is_file() and not f.is_symlink() and f.stat().st_size>1024*1024:
   h=hashlib.sha256(f.read_bytes()).hexdigest()
   if h in seen:
    f.unlink();f.symlink_to(seen[h])
   else:seen[h]=f.name
for target in [app/'payload',win/'payload']:target.mkdir(parents=True,exist_ok=True)
# Refresh the UI only; the staging script never copies generated game content.
for name in ['server.py','index.html']:shutil.copy2(ROOT/'desktop'/name,guest/'app'/name)
disk=work/'rootfs.img'
if disk.exists():disk.unlink()
with disk.open('wb') as f:f.truncate(4*1024**3)
subprocess.run(['mke2fs','-q','-t','ext4','-F','-m','0','-E','root_owner=0:0','-d',str(guest),str(disk)],check=True)
qcow=work/'rootfs.qcow2'
qcow.unlink(missing_ok=True)
subprocess.run(['qemu-img','convert','-c','-f','raw','-O','qcow2',str(disk),str(qcow)],check=True)
kernel=next((work/'kernel/boot').glob('vmlinuz-*'))
for target in [app/'payload',win/'payload']:
 shutil.copyfile(kernel,target/'vmlinuz')
 # Sparse copy avoids filling the packager's disk with unused guest blocks.
 shutil.copyfile(qcow,target/'rootfs.qcow2')
 (target/'rootfs.img').unlink(missing_ok=True)
 (target/'initrd.gz').unlink(missing_ok=True)
host=app/'host';seen=set()
def copy(source):
 source=Path(source)
 if str(source) in seen:return
 seen.add(str(source));dest=host/str(source).lstrip('/');dest.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(source.resolve(),dest)
 deps=subprocess.run(['ldd',str(source.resolve())],capture_output=True,text=True).stdout
 for p in re.findall(r'(?:=>\s+|^\s*)(/[^\s]+)',deps,re.M):copy(p)
copy('/usr/bin/qemu-system-x86_64')
# Explicitly stage any loadable QEMU module and its dependencies as well.
modules=Path('/usr/lib/x86_64-linux-gnu/qemu')
if modules.exists():
 for f in modules.glob('*.so'):copy(f)
firmware=app/'firmware';firmware.mkdir(exist_ok=True)
for folder in ['/usr/share/qemu','/usr/share/seabios']:
 for f in Path(folder).iterdir():
  if f.is_file() and f.suffix not in ['.fd','.dtb','.dtbo']:
   shutil.copy2(f,firmware/f.name)
source=ROOT/'desktop/launcher.c'
subprocess.run(['gcc','-O2','-static','-s',str(source),'-o',str(app/'AppRun')],check=True)
(app/'Rygar-Saturn.desktop').write_text('[Desktop Entry]\nType=Application\nName=Rygar Saturn RC1\nExec=AppRun\nIcon=rygar-saturn\nCategories=Utility;\nTerminal=false\n')
(app/'rygar-saturn.svg').write_text('<svg xmlns="http://www.w3.org/2000/svg" width="256" height="256"><rect width="256" height="256" rx="40" fill="#21182c"/><circle cx="128" cy="128" r="91" fill="none" stroke="#e1b54e" stroke-width="15"/><text x="128" y="170" text-anchor="middle" font-family="serif" font-weight="bold" font-size="120" fill="#e1b54e">R</text></svg>')
shutil.copytree(guest/'licenses',app/'licenses',dirs_exist_ok=True)
# Relocatable MinGW cross compiler, extracted from official Ubuntu packages.
tools=work/'host-tools/usr';gcc=tools/'bin/x86_64-w64-mingw32-gcc-posix';env=dict(os.environ,PATH=str(tools/'bin')+os.pathsep+os.environ['PATH'])
cmd=[str(gcc),'-O2','-s','-static','-municode','-mwindows','-I'+str(tools/'x86_64-w64-mingw32/include'),'-B'+str(tools/'x86_64-w64-mingw32/lib')+'/',str(source),'-o',str(win/'Rygar-Saturn.exe'),'-lws2_32','-lshell32','-ladvapi32']
subprocess.run(cmd,env=env,check=True)
qemu=work/'qemu-windows';(win/'qemu/share').mkdir(parents=True,exist_ok=True)
for f in qemu.iterdir():
 if f.is_file() and (f.suffix.lower()=='.dll' or f.name in ['qemu-system-x86_64.exe','COPYING','COPYING.LIB','README.rst','VERSION']):shutil.copy2(f,win/'qemu'/f.name)
for f in (qemu/'share').iterdir():
 if f.is_file() and f.suffix not in ['.fd','.dtb','.dtbo']:shutil.copy2(f,win/'qemu/share'/f.name)
shutil.copytree(guest/'licenses',win/'licenses',dirs_exist_ok=True)
# Include the exact appliance UI/packaging source with both distributions.
for target in [app,win]:
 shutil.copytree(ROOT/'desktop',target/'appliance-source',dirs_exist_ok=True,ignore=shutil.ignore_patterns('__pycache__'))
 shutil.copy2(ROOT/'desktop/THIRD_PARTY.md',target/'licenses/THIRD_PARTY.md')
 (target/'LEEME.txt').write_text('RYGAR SATURN RC1\n\nTodas las herramientas incluidas. Solo necesitas tu ROM Rygar (US set 1).\nEl programa abre una interfaz local en tu navegador y no necesita Internet.\nRecomendado: equipo x86-64, 8 GB de RAM o mas. El proceso puede tardar varios minutos.\nLa ROM se procesa en un entorno temporal privado y se descarta al cerrar.\nGuarda el ZIP final antes de pulsar Cerrar programa.\nExtrae todos los archivos del ZIP juntos y carga rygar_console.cue en Fenrir.\n')
subprocess.run(['mksquashfs',str(app),str(work/'app.squashfs'),'-noappend','-comp','zstd','-Xcompression-level','15','-processors','2'],check=True)
image=out/'Rygar-Saturn-RC1-Linux-x86_64.AppImage.tmp'
with image.open('wb') as target:
 for p in [work/'runtime-no-fuse',work/'app.squashfs']:
  with p.open('rb') as f:shutil.copyfileobj(f,target)
image.chmod(0o755)
image.replace(out/'Rygar-Saturn-RC1-Linux-x86_64.AppImage')
script=work/'installer.nsi';script.write_text('''Unicode true
Name "Rygar Saturn RC1"
OutFile "'''+str(out/'Rygar-Saturn-RC1-Windows-x64.exe.tmp')+'''"
InstallDir "$LOCALAPPDATA\\Rygar-Saturn-RC1"
RequestExecutionLevel user
SetCompressor /SOLID lzma
Page directory
Page instfiles
Section
SetOutPath "$INSTDIR"
File /r "'''+str(win)+'''/*"
CreateShortcut "$DESKTOP\\Rygar Saturn RC1.lnk" "$INSTDIR\\Rygar-Saturn.exe"
Exec '"$INSTDIR\\Rygar-Saturn.exe"'
SectionEnd
''')
env['NSISDIR']=str(tools/'share/nsis');subprocess.run([str(tools/'bin/makensis'),str(script)],env=env,check=True)
(out/'Rygar-Saturn-RC1-Windows-x64.exe.tmp').replace(out/'Rygar-Saturn-RC1-Windows-x64.exe')
print('Packaged both platforms',flush=True)
