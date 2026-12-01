#!/usr/bin/env python3
"""Rebuild SH-2 hot/cold placement without changing the proven instruction set."""
import json,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'recomp'))
from partition import emit_region,DRIVER
out=ROOT/'engine/generated';coverage=json.loads((out/'coverage.json').read_text());instructions=coverage['instructions'];keys=set(json.loads((ROOT/'reference/logic/hot_addresses.json').read_text()))
hot=[];cold=[]
for i in instructions:(hot if (i['pc'] if i['pc']<0xc000 else 0x10000+i['bank']*0x800+(i['pc']&0x7ff)) in keys else cold).append(i)
assert len(hot)+len(cold)==coverage['translated_instructions'] and hot and cold
# Keep tiny frequently-called helpers in both code regions, avoiding a complete
# hot/cold handoff merely to index a table or update an actor coordinate.
shared_keys={8,9,10,12,13,16,17,18,19,20,24,25,26,0x9c31}
shared=[i for i in hot if i['pc'] in shared_keys]
cold+=shared
source,report=emit_region(hot);cold_source,cold_report=emit_region(cold,True,recovery_instructions=instructions)
def write_changed(path,text):
 if not path.exists() or path.read_text()!=text:path.write_text(text)
write_changed(out/'rygar_blocks.c',source);write_changed(out/'rygar_cold.c',cold_source);write_changed(out/'rygar_dispatch.c',DRIVER)
report.update(partitioned_native=True,cold=cold_report,total_instructions=len(instructions),shared_cold_instructions=len(shared));(out/'blocks.json').write_text(json.dumps(report,indent=2)+'\n')
print(f'Unchanged {len(instructions)} instructions: {len(hot)} HWRAM, {len(cold)} LWRAM ({len(shared)} shared copies)')
