#!/usr/bin/env python3
"""Translate observed Z80 instruction addresses into C, without runtime decoding.

By default, only starts demonstrated by MAME are emitted. --static-closure
adds reachable instructions using the ROM-specific audited control-flow tables.
Unknown addresses stop execution; they never fall back to an interpreter.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
from blocks import emit_blocks
from partition import emit_region,DRIVER

ROOT=Path(__file__).resolve().parents[1]


def translate(rom,pc,bank=0):
    start=pc; pos=pc; index=None; prefix=0; rfetch=1
    def byte():
        nonlocal pos
        addr=pos;pos=(pos+1)&65535
        offset=addr if addr<0xc000 else 0x10000+bank*0x800+(addr&0x7ff)
        if not(addr<0xc000 or 0xf000<=addr<0xf800):raise ValueError(f'Instruction outside ROM at {addr:04x}')
        return rom[offset]
    def word():
        a=byte();return a+256*byte()
    op=byte()
    while op in (0xdd,0xfd):
        index='ix' if op==0xdd else 'iy';prefix+=4;rfetch+=1;op=byte()
    x,y,z=op>>6,(op>>3)&7,op&7;p,q=y>>1,y&1
    body=[];cycles=4+prefix;label=''
    def emit(s):body.append(s)
    def pair(n,af=False):return ['bc','de',index or 'hl','af' if af else 'sp'][n]
    def rp(name):return f'z->{name}' if name in ('ix','iy','sp') else f'get_{name}(z)'
    def wp(name,v):return f'z->{name}=(uint16_t)({v});' if name in ('ix','iy','sp') else f'set_{name}(z,{v});'
    conditions=['!(z->f&FZ)','z->f&FZ','!(z->f&FC)','z->f&FC','!(z->f&FP)','z->f&FP','!(z->f&FS)','z->f&FS']
    ea='get_hl(z)'
    def displacement():
        nonlocal ea
        d=byte();d=d-256 if d&128 else d
        ea=f'(uint16_t)(z->{index}+({d}))'
        emit(f'z->wz={ea};')
    def reg(n,real_hl=False):
        if n==6:return f'rygar_read(m,{ea})'
        if index and not real_hl and n in (4,5):return f'(uint8_t)(z->{index}'+('>>8)' if n==4 else ')')
        return 'z->'+['b','c','d','e','h','l',None,'a'][n]
    def wr(n,v,real_hl=False):
        if n==6:return f'rygar_write(m,{ea},{v});'
        if index and not real_hl and n in (4,5):return f'z->{index}=(z->{index}&'+('0xff)|((uint16_t)(' +v+')<<8);' if n==4 else '0xff00)|(uint8_t)('+v+');')
        return reg(n,real_hl)+'=(uint8_t)('+v+');'
    def jump(target):emit(f'z->pc=z->wz=0x{target:04x};')
    if op==0xcb:
        if index:displacement();rfetch-=1
        cb=byte();rfetch+=1
        cx,cy,cz=cb>>6,(cb>>3)&7,cb&7
        arg=6 if index else cz
        value=reg(arg)
        if cx==0:
            emit(f'uint8_t v=rotate(z,{cy},{value});');emit(wr(arg,'v'))
            if index and cz!=6:emit(wr(cz,'v',True))
        elif cx==1:
            bits='((z->wz>>8)&(FY|FX))' if arg==6 else '(v&(FY|FX))'
            emit(f'uint8_t v={value};z->f=(z->f&FC)|FH|{bits}|((v&{1<<cy})?0:(FZ|FP))'+ ('|(v&FS);' if cy==7 else ';'))
        else:
            emit(f'uint8_t v={value}'+(f'&~{1<<cy};' if cx==2 else f'|{1<<cy};'));emit(wr(arg,'v'))
            if index and cz!=6:emit(wr(cz,'v',True))
        cycles=(20 if cx==1 else 23) if index else (12 if cx==1 else 15) if cz==6 else 8
    elif op==0xed:
        ed=byte();rfetch+=1
        ex,ey,ez=ed>>6,(ed>>3)&7,ed&7;ep,eq=ey>>1,ey&1
        cycles=8+prefix
        if ex==1:
            if ez==0 or ez==1:raise ValueError(f'Unimplemented Z80 I/O instruction ED{ed:02x}')
            elif ez==2:emit(wp('hl',f'adc16(z,get_hl(z),{rp(["bc","de","hl","sp"][ep])},{not eq:d})'));cycles=15+prefix
            elif ez==3:
                address=word();name=['bc','de','hl','sp'][ep]
                emit(wp(name,f'read16(m,0x{address:04x})') if eq else f'write16(m,0x{address:04x},{rp(name)});')
                emit(f'z->wz=0x{(address+1)&65535:04x};');cycles=20+prefix
            elif ez==4:emit('uint8_t v=z->a;z->a=0;alu(z,2,v);')
            elif ez==5:emit('z->pc=z->wz=pop(m);z->iff1=z->iff2;');cycles=14+prefix
            elif ez==6:emit(f'z->im={[0,0,1,2,0,0,1,2][ey]};')
            elif ez==7:
                if ey==0:emit('z->i=z->a;');cycles=9+prefix
                elif ey==1:emit('z->r=z->a;');cycles=9+prefix
                elif ey in (2,3):emit(f'z->a=z->{"i" if ey==2 else "r"};z->f=(z->f&FC)|sz53(z->a)|(z->iff2?FP:0);');cycles=9+prefix
                elif ey in (4,5):
                    emit('uint8_t v=rygar_read(m,get_hl(z)),a=z->a;')
                    if ey==4:emit('rygar_write(m,get_hl(z),(a<<4)|(v>>4));z->a=(a&0xf0)|(v&15);')
                    else:emit('rygar_write(m,get_hl(z),(v<<4)|(a&15));z->a=(a&0xf0)|(v>>4);')
                    emit('z->f=(z->f&FC)|sz53p(z->a);z->wz=get_hl(z)+1;');cycles=18+prefix
        elif ex==2 and ey>=4 and ez<4:
            direction=-1 if ey&1 else 1;repeat=ey>=6
            if ez==0:
                emit(f'uint8_t v=rygar_read(m,get_hl(z));rygar_write(m,get_de(z),v);set_hl(z,get_hl(z)+({direction}));set_de(z,get_de(z)+({direction}));set_bc(z,get_bc(z)-1);v+=z->a;z->f=(z->f&(FS|FZ|FC))|(get_bc(z)?FP:0)|(v&FX)|((v&2)<<4);')
                test='get_bc(z)!=0'
            elif ez==1:
                emit(f'uint8_t v=rygar_read(m,get_hl(z)),a=z->a,res=a-v;uint8_t half=(a^v^res)&FH;set_hl(z,get_hl(z)+({direction}));set_bc(z,get_bc(z)-1);z->f=(z->f&FC)|FN|(res&FS)|(res?0:FZ)|half|(get_bc(z)?FP:0);res-=!!half;z->f|=(res&FX)|((res&2)<<4);z->wz+=({direction});')
                test='get_bc(z)!=0 && !(z->f&FZ)'
            else:raise ValueError(f'Unimplemented block I/O ED{ed:02x}')
            cycles=16+prefix
            if repeat:emit(f'if({test}){{z->pc=0x{start:04x};z->wz=z->pc+1;z->f=(z->f&~(FY|FX))|((z->pc>>8)&(FY|FX));z->cycles+=5;}}')
        # Remaining ED encodings are hardware NOPs.
    elif x==0:
        if z==0:
            if y==0:pass
            elif y==1:emit('uint16_t v=get_af(z);set_af(z,z->af2);z->af2=v;')
            else:
                d=byte();d-=256 if d&128 else 0;target=(pos+d)&65535
                if y==2:emit(f'if(--z->b){{z->pc=z->wz=0x{target:04x};z->cycles+=5;}}');cycles=8+prefix
                elif y==3:jump(target);cycles=12+prefix
                else:emit(f'if({conditions[y-4]}){{z->pc=z->wz=0x{target:04x};z->cycles+=5;}}');cycles=7+prefix
        elif z==1:
            name=pair(p)
            if not q:emit(wp(name,f'0x{word():04x}'));cycles=10+prefix
            else:emit(wp(pair(2),f'add16(z,{rp(pair(2))},{rp(name)})'));cycles=11+prefix
        elif z==2:
            if p<2:
                address=rp(pair(p))
                emit(f'z->a=rygar_read(m,{address});z->wz={address}+1;' if q else f'rygar_write(m,{address},z->a);z->wz=(z->a<<8)|(({address}+1)&255);');cycles=7+prefix
            else:
                address=word()
                if p==2:emit(wp(pair(2),f'read16(m,0x{address:04x})') if q else f'write16(m,0x{address:04x},{rp(pair(2))});');cycles=16+prefix
                else:emit(f'z->a=rygar_read(m,0x{address:04x});' if q else f'rygar_write(m,0x{address:04x},z->a);');cycles=13+prefix
                emit(f'z->wz='+ (f'(z->a<<8)|0x{(address+1)&255:02x};' if p==3 and not q else f'0x{(address+1)&65535:04x};'))
        elif z==3:emit(wp(pair(p),f'{rp(pair(p))}+({-1 if q else 1})'));cycles=6+prefix
        elif z in (4,5):
            if y==6 and index:displacement()
            emit(wr(y,f'{"inc8" if z==4 else "dec8"}(z,{reg(y)})'))
            cycles=(23 if index else 11) if y==6 else 4+prefix
        elif z==6:
            if y==6 and index:displacement()
            emit(wr(y,str(byte())));cycles=(19 if index else 10) if y==6 else 7+prefix
        elif z==7:
            if y<4:
                emit('uint8_t old=z->f;z->a=rotate(z,'+str(y)+',z->a);z->f=(old&(FS|FZ|FP))|(z->a&(FY|FX))|(z->f&FC);')
            elif y==4:emit('daa(z);')
            elif y==5:emit('z->a^=255;z->f=(z->f&(FS|FZ|FP|FC))|FH|FN|(z->a&(FY|FX));')
            elif y==6:emit('z->f=(z->f&(FS|FZ|FP))|(z->a&(FY|FX))|FC;')
            else:emit('z->f=(z->f&(FS|FZ|FP))|(z->a&(FY|FX))|((z->f&FC)?FH:FC);')
    elif x==1:
        if y==6 and z==6:emit('z->halted=1;')
        else:
            if index and (y==6 or z==6):displacement()
            emit(wr(y,reg(z, bool(index and y==6)),bool(index and z==6)))
            cycles=(19 if index else 7) if y==6 or z==6 else 4+prefix
    elif x==2:
        if index and z==6:displacement()
        emit(f'alu(z,{y},{reg(z)});');cycles=(19 if index else 7) if z==6 else 4+prefix
    elif x==3:
        if z==0:emit(f'if({conditions[y]}){{z->pc=z->wz=pop(m);z->cycles+=6;}}');cycles=5+prefix
        elif z==1:
            if not q:emit(wp(pair(p,True),'pop(m)'));cycles=10+prefix
            elif p==0:emit('z->pc=z->wz=pop(m);');cycles=10+prefix
            elif p==1:emit('uint16_t v=get_bc(z);set_bc(z,z->bc2);z->bc2=v;v=get_de(z);set_de(z,z->de2);z->de2=v;v=get_hl(z);set_hl(z,z->hl2);z->hl2=v;')
            elif p==2:emit(f'z->pc={rp(pair(2))};')
            elif p==3:emit(f'z->sp={rp(pair(2))};');cycles=6+prefix
        elif z==2:
            address=word();emit(f'z->wz=0x{address:04x};if({conditions[y]})z->pc=z->wz;');cycles=10+prefix
        elif z==3:
            if y==0:jump(word());cycles=10+prefix
            elif y in (2,3):raise ValueError('Unimplemented Z80 immediate I/O')
            elif y==4:emit(f'uint16_t v=read16(m,z->sp);write16(m,z->sp,{rp(pair(2))});{wp(pair(2),"v")}z->wz=v;');cycles=19+prefix
            elif y==5:emit('uint16_t v=get_hl(z);set_hl(z,get_de(z));set_de(z,v);')
            elif y==6:emit('z->iff1=z->iff2=0;z->ei_delay=0;')
            elif y==7:emit('z->iff1=z->iff2=1;z->ei_delay=1;')
            else:raise ValueError(f'Unexpected opcode {op:02x}')
        elif z==4:
            address=word();emit(f'z->wz=0x{address:04x};if({conditions[y]}){{push(m,0x{pos:04x});z->pc=z->wz;z->cycles+=7;}}');cycles=10+prefix
        elif z==5:
            if not q:emit(f'push(m,{rp(pair(p,True))});');cycles=11+prefix
            elif p==0:
                address=word();emit(f'push(m,0x{pos:04x});');jump(address);cycles=17+prefix
            else:raise ValueError(f'Unexpected prefix opcode {op:02x}')
        elif z==6:emit(f'alu(z,{y},{byte()});');cycles=7+prefix
        elif z==7:emit(f'push(m,0x{pos:04x});');jump(y*8);cycles=11+prefix
    # Native console invincibility branches at the original lethal handlers.
    # Keep the translated original path byte-for-byte when the mode is off.
    if pc==0x45de:
        body=['if(m->invincible){m->blocked_damage++;z->pc=z->wz=pop(m);}else{'+''.join(body)+'}']
    elif pc==0x3d01:
        body=['if(m->invincible){rygar_invincible_rescue(m);z->pc=z->wz=pop(m);}else{'+''.join(body)+'}']
    return dict(pc=pc,bank=bank,next=pos,body=body,cycles=cycles,rfetch=rfetch,
        bytes=bytes(rom[(a if a<0xc000 else 0x10000+bank*0x800+(a&0x7ff))] for a in range(start,pos)).hex())


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--static-closure',action='store_true',help='Include direct branch/call closure; report unresolved bank and indirect entries')
    ap.add_argument('--partition-native',action='store_true',help='Keep known hot addresses in HWRAM and compile the rest for LWRAM')
    ap.add_argument('--control-flow',type=Path,default=ROOT/'reference/logic/control_flow.json')
    ap.add_argument('--hot-addresses',type=Path,default=ROOT/'reference/logic/hot_addresses.json')
    ap.add_argument('trace',type=Path,nargs='+')
    args=ap.parse_args()
    rom=(ROOT/'extracted/maincpu.bin').read_bytes()
    keys={(0,0)}
    for path in args.trace:
        if path.suffix=='.json':
            meta=json.loads(path.read_text())
            if meta['program_sha256']!=hashlib.sha256(rom).hexdigest():raise SystemExit('Coverage metadata uses another ROM')
            keys.update(tuple(key) for key in meta['instruction_keys']);continue
        bank=0
        for line in path.open():
            m=re.search(r'([0-9A-F]{4}):\s+',line)
            if m:
                pc=int(m[1],16)
                state=line[:m.start()].split()
                if len(state)==19:bank=int(state[-1],16)
                if 0xc000<=pc<0xf000 or pc>=0xf800:raise SystemExit(f'Execution outside ROM at {pc:04x}')
                if pc>=0xf000 and len(state)!=19:raise SystemExit('Banked trace requires bank identification')
                keys.add((pc,bank if pc>=0xf000 else 0))
    observed=set(keys);indirect=[];banked_entries=[];resolved={};bank_calls={}
    flow=json.loads(args.control_flow.read_text()) if args.static_closure else {}
    if flow:
        if flow['program_sha256']!=hashlib.sha256(rom).hexdigest():raise SystemExit('Control-flow evidence is for another ROM')
        for table in flow['tables']:
            start=int(table['address'],0)
            targets=[int.from_bytes(rom[start+j*2:start+j*2+2],'little') for j in range(table['entries'])]
            if any(target>=0xc000 for target in targets):raise SystemExit(f'Invalid dispatch table at {start:04x}')
            for site in table['sites']:resolved[int(site,0)]=targets
        for item in flow['register_targets']:resolved[int(item['site'],0)]=[int(target,0) for target in item['targets']]
        for item in flow['banked_calls']:
            at=int(item['select_pc'],0);expected=bytes.fromhex(item['select_bytes'])
            if rom[at:at+len(expected)]!=expected:raise SystemExit('Bank selector evidence mismatch')
            bank_calls[int(item['source'],0),int(item['target'],0)]=item['bank']
    if args.static_closure:
        pending=list(keys)
        while pending:
            pc,bank=pending.pop();ins=translate(rom,pc,bank);body='\n'.join(ins['body'])
            targets=[int(x,16) for x in re.findall(r'z->pc=(?:z->wz=)?0x([0-9a-fA-F]{4})',body)]
            if 'z->pc=z->wz;' in body:targets += [int(x,16) for x in re.findall(r'z->wz=0x([0-9a-fA-F]{4})',body)]
            if 'z->pc' not in body or 'if(' in body or re.search(r'push\(m,0x[0-9a-fA-F]{4}\)',body):targets.append(ins['next'])
            if 'z->pc' in body and not targets and 'pop(m)' not in body:
                if pc in resolved:targets+=resolved[pc]
                else:indirect.append(dict(pc=pc,bank=bank,body=body))
            for target in targets:
                if 0xf000<=target<0xf800 and pc<0xc000:
                    selected=bank_calls.get((pc,target))
                    if selected is None and pc>=8:
                        prefix=rom[pc-8:pc]
                        if prefix[0]==0x3e and prefix[2:]==bytes.fromhex('327fc93208f8'):
                            selected=prefix[1]>>3
                    if selected is None:banked_entries.append(dict(source=pc,target=target));continue
                    key=(target,selected)
                    if key not in keys:keys.add(key);pending.append(key)
                    continue
                if target>=0xc000 and not 0xf000<=target<0xf800:raise SystemExit(f'CFG leaves ROM at {target:04x} from {pc:04x} bank {bank} bytes {ins["bytes"]}')
                key=(target,bank if target>=0xf000 else 0)
                if key not in keys:keys.add(key);pending.append(key)
    result=[]
    for pc,bank in sorted(keys):
        try:result.append(translate(rom,pc,bank))
        except ValueError as e:raise SystemExit(f'{pc:04x}: {e}')
    lines=['/* Generated by recomp/recompile.py. No opcode fetch/decode at runtime. */','#include "../z80.h"',
        'int rygar_step(rygar_machine_t *m) {','z80_t *z=&m->cpu;',
        'if(z->error)return 0; if(z->halted){z->cycles+=4;z->r=(z->r&128)|((z->r+1)&127);return 1;}',
        'unsigned key=z->pc;if(key>=0xf000&&key<0xf800)key=0x10000+m->bank*0x800+(key&0x7ff);',
        'switch(key) {']
    for ins in result:
        key=ins['pc'] if ins['pc']<0xc000 else 0x10000+ins['bank']*0x800+(ins['pc']&0x7ff)
        if ins['pc']==0x2baa:
            lines += [f'case 0x{key:05x}: {{', '#if !defined(RYGAR_NATIVE_LOGIC) || defined(RYGAR_TEST_INPUTS)', 'rygar_test_before_opcode(m,0x2baa);','#endif']
        else:lines.append(f'case 0x{key:05x}: {{ /* {ins["bytes"]} */')
        lines += [
            f'z->pc=0x{ins["next"]:04x};z->r=(z->r&128)|((z->r+{ins["rfetch"]})&127);',
            'if(z->ei_delay)--z->ei_delay;', *ins['body'],f'z->cycles+={ins["cycles"]};z->instructions++;return 1;','}']
    lines += ['default:z->error=1;z->missing_key=key;return 0;','}','}']
    out=ROOT/'engine/generated';out.mkdir(exist_ok=True)
    if args.partition_native:
        hot_keys=set(json.loads(args.hot_addresses.read_text()))
        hot=[i for i in result if (i['pc'] if i['pc']<0xc000 else 0x10000+i['bank']*0x800+(i['pc']&0x7ff)) in hot_keys]
        cold=[i for i in result if i not in hot]
        if not hot or not cold:raise SystemExit('Partition must have both hot and cold code')
        blocks,block_report=emit_region(hot)
        cold_source,cold_report=emit_region(cold,cold=True)
        (out/'rygar_cold.c').write_text(cold_source)
        (out/'rygar_dispatch.c').write_text(DRIVER)
        block_report.update(partitioned_native=True,cold=cold_report,total_instructions=len(result))
    else:
        blocks,block_report=emit_blocks(result)
        for name in ['rygar_cold.c','rygar_dispatch.c']:(out/name).unlink(missing_ok=True)
    (out/'rygar_blocks.c').write_text(blocks)
    (out/'blocks.json').write_text(json.dumps(block_report,indent=2)+'\n')
    (out/'rygar_code.c').write_text('\n'.join(lines)+'\n')
    (out/'coverage.json').write_text(json.dumps(dict(translated_instructions=len(result),banked_instructions=sum(i['pc']>=0xf000 for i in result),instructions=result,observed_instructions=len(observed),static_closure=args.static_closure,unresolved_banked_entries=banked_entries,indirect_sites=indirect),indent=2)+'\n')
    print(f'Generated {len(result)} statically translated instructions')


if __name__=='__main__':main()
