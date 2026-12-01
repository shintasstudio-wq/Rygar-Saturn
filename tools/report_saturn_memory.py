#!/usr/bin/env python3
"""Report static Saturn memory and the headroom protected by resources.ld."""
import argparse,json,subprocess,re
from pathlib import Path
ap=argparse.ArgumentParser(description=__doc__)
ap.add_argument('elf',type=Path)
ap.add_argument('--out',type=Path,required=True)
args=ap.parse_args()
symbols={}
for line in subprocess.check_output(['sh-elf-nm','--defined-only',str(args.elf)],text=True).splitlines():
    fields=line.split()
    if len(fields)==3:symbols[fields[2]]=int(fields[0],16)
size=subprocess.check_output(['sh-elf-size',str(args.elf)],text=True).splitlines()[1].split()
end=symbols['___end'];tail=0x06100000-end;stack=0x8000
header=(Path(__file__).resolve().parents[1]/'saturn/resources.h').read_text()
def resource(name):return int(re.search(r'#define\s+'+name+r'\s+(0x[0-9a-fA-F]+)U',header)[1],16)
cold_start=symbols.get('___rygar_cold_start',0)
cold_end=symbols.get('___rygar_cold_end',cold_start)
cold_size=cold_end-cold_start
report=dict(text_bytes=int(size[0])-cold_size,native_cold_lwram_bytes=cold_size,native_cold_start=f'{cold_start:08x}',data_bytes=int(size[1]),bss_bytes=int(size[2]),
    static_end=f'{end:08x}',hwram_tail_shared_by_heap_and_stack_bytes=tail,
    stack_budget_bytes=stack,conservative_dynamic_capacity_bytes=tail-stack,
    minimum_dynamic_capacity_bytes=0x20000,static_link_guard_passed=tail>=stack+0x20000,
    audio_work_lwram_start=f'{0x00200000+resource("RYGAR_AUDIO_WORK_OFFSET"):08x}',audio_work_lwram_reserved_bytes=resource('RYGAR_AUDIO_WORK_BYTES'),
    sound_ram_total_including_future_driver_and_samples_bytes=0x80000,
    audio_implemented=any(name.lstrip('_')=='rygar_music_init' for name in symbols),effects_implemented=any(name.lstrip('_')=='rygar_effects_command' for name in symbols))
if report['audio_implemented']:report['music_backend']='CD-DA'
args.out.write_text(json.dumps(report,indent=2)+'\n')
if not report['static_link_guard_passed']:raise SystemExit('Insufficient HWRAM headroom')
