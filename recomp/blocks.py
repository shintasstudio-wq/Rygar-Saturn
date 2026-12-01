"""Directly linked native C: fixed branches use labels, never an opcode switch.

The address dispatcher is entered only at run entry, interrupt entry and indirect
branches. A local 32-bit clock counts cycles between scheduler events. Every
instruction boundary still honors the exact interrupt/deadline semantics.
"""
import re
from collision import emit_collision_function
from physics import emit_physics_function


def emit_blocks(instructions,fuse=False,recovery_instructions=None):
    by_key={i['pc'] if i['pc']<0xc000 else 0x10000+i['bank']*0x800+(i['pc']&0x7ff):i for i in instructions}
    recovery_by_key=by_key if recovery_instructions is None else {i['pc']:i for i in recovery_instructions if i['pc']<0xc000}
    lines=['/* Generated native C with direct links. No rygar_step or interpreter fallback. */',
        '#define RYGAR_INLINE_MEMORY 1','#define RYGAR_FIXED_ALU 1','#include "../z80.h"',
        '#ifdef RYGAR_NATIVE_LOGIC','#define COUNT(n) ((void)0)','#define SAVE_COUNT() ((void)0)',
        '#else','#define COUNT(n) (executed+=(n))','#define SAVE_COUNT() do {z->instructions+=executed;executed=0;} while(0)','#endif',
        'int rygar_run(rygar_machine_t *m,uint64_t limit) {',
        'z80_t *const z=&m->cpu; uint64_t origin=z->cycles; uint32_t ticks=0,deadline=0;',
        '#ifndef RYGAR_NATIVE_LOGIC','uint32_t executed=0;','#endif',
        'uint32_t refresh=z->r;uint8_t dispatched_ei;unsigned key;goto service;',
        'service:',
        'z->cycles=origin+ticks;z->r=(z->r&128)|(refresh&127);SAVE_COUNT();',
        'if(z->error)return 0;if(z->cycles>=limit)return 1;',
        'rygar_poll_irq(m);if(z->error)return 0;',
        'origin=z->cycles;ticks=0;refresh=z->r;',
        '/* Original step runner executes one instruction after an IRQ ack even',
        ' * if its 13 cycles cross the caller deadline. Preserve that contract. */',
        'if(origin>=limit)deadline=1;else {',
        'uint64_t until=limit-origin;if(until>m->next_irq-origin)until=m->next_irq-origin;',
        'deadline=until>0x7fffffffU?0x7fffffffU:(uint32_t)until;}',
        'if(z->ei_delay && deadline>1)deadline=1;',
        'if(z->halted){ticks=4;z->r=(z->r&128)|((z->r+1)&127);goto service;}',
        'dispatch:',
        'key=z->pc;if(key>=0xf000&&key<0xf800)key=0x10000+m->bank*0x800+(key&0x7ff);',
        'dispatched_ei=z->ei_delay;if(dispatched_ei)--z->ei_delay;',
        'switch(key){']
    for key in sorted(by_key):lines.append(f'case 0x{key:05x}:goto L{key:05x};')
    lines += ['default:z->ei_delay=dispatched_ei;z->error=1;z->missing_key=key;goto finish;','}']
    # The old -Os build retained one generic ALU with an operation selector.
    # Emit small native arithmetic helpers specialized by operation and constant.
    constants=set()
    for ins in instructions:
        constants.update((int(op),int(value)) for op,value in re.findall(r'alu\(z,([0-7]),([0-9]+)\)', '\n'.join(ins['body'])))
    helpers=[]
    for op in range(8):
        attr='inline __attribute__((always_inline,unused))' if op in (0,2,4,5,6,7) else '__attribute__((noinline,unused))'
        selfattr='inline __attribute__((always_inline,unused))' if op in (4,5,6,7) else '__attribute__((noinline,unused))'
        helpers += [f'static {attr} void op_alu_{op}(z80_t *z,uint8_t v){{alu(z,{op},v);}}',
                    f'static {selfattr} void self_alu_{op}(z80_t *z){{alu(z,{op},z->a);}}']
    for op,value in sorted(constants):
        if op==7:
            flags=[]
            for a in range(256):
                result=(a-value)&255
                f=(result&128)|(64 if result==0 else 0)|2|((a^value^result)&16)|(value&40)
                f|=4 if ((a^value)&(a^result)&128) else 0
                f|=1 if a<value else 0
                flags.append(f)
            helpers.append(f'static const uint8_t cp_flags_{value}[256]={{'+','.join(str(f) for f in flags)+'};')
            helpers.append(f'static inline __attribute__((always_inline,unused)) void const_alu_7_{value}(z80_t *z){{z->f=cp_flags_{value}[z->a];}}')
        else:
            attr='inline __attribute__((always_inline,unused))' if op in (4,5,6) else '__attribute__((noinline,unused))'
            helpers.append(f'static {attr} void const_alu_{op}_{value}(z80_t *z){{alu(z,{op},{value});}}')
    helpers+=['#ifndef RYGAR_NATIVE_LOGIC','int rygar_test_const_cp(z80_t *z,unsigned value){switch(value){']
    for op,value in sorted(constants):
        if op==7:helpers.append(f'case {value}:const_alu_7_{value}(z);return 1;')
    helpers+=['default:return 0;}}','#endif']
    insertion=lines.index('int rygar_run(rygar_machine_t *m,uint64_t limit) {')
    lines[insertion:insertion]=helpers
    direct_edges=0;indirect_sites=0
    def link(pc):
        nonlocal direct_edges
        if pc<0xc000 and pc in by_key:
            direct_edges+=1;return f'goto L{pc:05x};'
        return f'z->pc=0x{pc:04x};goto dispatch;'
    # Native basic blocks: one event guard, unchanged ordered C operations.
    # The original instruction entries remain for IRQ/deadline boundaries.
    fused={}
    if fuse:
        special={0x04bc,0x04e1,0x655d,0x7041,0x6ff8,0x7006,0x3fbc,0x1068,0x108e,0x0e71,0x1150,0x61c5,0x619a,0xf6b,0x627f,0x6268,0x2baa}
        entries=set(special)
        for k,i in by_key.items():
            b='\n'.join(i['body'])
            if 'z->pc' in b:
                entries.add(i['next'])
                entries.update(int(x,16) for x in re.findall(r'z->(?:pc|wz)=(?:z->wz=)?0x([0-9a-fA-F]{4})',b))
        previous=None
        for k,i in sorted(by_key.items()):
            if previous is None or previous['next']!=i['pc'] or 'z->pc' in '\n'.join(previous['body']):entries.add(k)
            previous=i
        for start in sorted(entries):
            if not (0x4100<=start<0x4500 or 0x6500<=start<0x7100 or 0x8500<=start<0x8900 or 0x9c00<=start<0x9d00):continue
            seq=[];pc=start
            while pc in by_key and len(seq)<12:
                i=by_key[pc];b='\n'.join(i['body'])
                if (seq and pc in entries) or pc in special or i['bytes']=='edb0':break
                if any(x in b for x in ['z->r','z->iff','z->ei_delay','z->halted']):break
                if 'z->cycles' in re.sub(r'z->cycles\+=\d+;','',b):break
                seq.append(i)
                if 'z->pc' in b:break
                pc=i['next']
            if len(seq)>=3:fused[start]=seq
    def native_body(i):
        b='\n'.join(i['body'])
        b=re.sub(r'alu\(z,([0-7]),([0-9]+)\)',lambda m:f'const_alu_{m[1]}_{m[2]}(z)',b)
        for op in range(8):
            b=b.replace(f'alu(z,{op},z->a)',f'self_alu_{op}(z)')
            b=b.replace(f'alu(z,{op},',f'op_alu_{op}(z,')
        if 0x6500<=i['pc']<0x7100 or 0x8500<=i['pc']<0x8900 or 0x9c00<=i['pc']<0x9d00:b=b.replace('rygar_write(', 'rygar_actor_write(')
        return b
    for key,ins in sorted(by_key.items()):
        pc=ins['pc'];body='\n'.join(ins['body']);nextpc=ins['next']
        body=re.sub(r'alu\(z,([0-7]),([0-9]+)\)',lambda m:f'const_alu_{m[1]}_{m[2]}(z)',body)
        for op in range(8):
            body=body.replace(f'alu(z,{op},z->a)',f'self_alu_{op}(z)')
            body=body.replace(f'alu(z,{op},',f'op_alu_{op}(z,')
        control='z->pc' in body or 'z->halted=1' in body
        lines.append(f'L{key:05x}: {{ /* {pc:04x}: {ins["bytes"]} */')
        if pc==0x7014:lines+=emit_collision_function(by_key)
        if pc==0x9c31:lines+=emit_physics_function(recovery_by_key)
        # Small original RST subroutines are frequent actor-table helpers.
        # One event guard covers the whole call; preserve ordered memory access.
        if pc in (0x0008,0x0010,0x0018):
            seqkeys=([8,9,10,12,13] if pc==8 else [16,17,18,19,20] if pc==16 else [24,16,17,18,19,20,25,26])
            if all(k in by_key for k in seqkeys):
                seq=[by_key[k] for k in seqkeys];cost=sum(i['cycles'] for i in seq)
                guard=' && z->sp>=0xc002 && z->sp<=0xd000' if pc==24 else ''
                lines += [f'if(ticks<deadline && deadline-ticks>={cost} && !z->ei_delay && !(m->irq_pending&&z->iff1){guard}){{']
                for i in seq:lines += ['{',native_body(i),'}']
                lines += [f'ticks+={cost};COUNT({len(seq)});refresh+={sum(i["rfetch"] for i in seq)};goto dispatch;','}']
        if key in fused:
            seq=fused[key]
            maximum=sum(i['cycles']+sum(map(int,re.findall(r'z->cycles\+=(\d+);','\n'.join(i['body'])))) for i in seq)
            raw='\n'.join(native_body(part) for part in seq)
            indexed=r'rygar_read\(m,\(uint16_t\)\(z->ix\+\((-?\d+)\)\)\)'
            indexed_write=r'rygar_(?:actor_)?write\(m,\(uint16_t\)\(z->ix\+\((-?\d+)\)\),(.+?)\);'
            direct_actor=bool(re.search(indexed,raw) or re.search(indexed_write,raw)) and not re.search(r'z->ix\s*(?:=|\+=|-=|\+\+|--)|(?:\+\+|--)z->ix',raw)
            actor_guard=' && (unsigned)(z->ix-0xc080)<0x0f00U' if direct_actor else ''
            lines += [f'if(ticks<deadline && deadline-ticks>={maximum} && !z->ei_delay && !(m->irq_pending&&z->iff1){actor_guard}){{']
            if direct_actor:lines.append('uint8_t *const actor=m->ram+(z->ix-0xc000);')
            for part in seq:
                b=native_body(part)
                if direct_actor:
                    b=re.sub(indexed,lambda m:f'actor[{m[1]}]',b)
                    b=re.sub(indexed_write,lambda m:'{actor['+m[1]+']='+m[2]+';\n#ifndef RYGAR_NATIVE_LOGIC\nm->writes++;\n#endif\n}',b)
                if 'z->pc' in b:lines.append(f'z->pc=0x{part["next"]:04x};')
                lines += ['{',b.replace('z->cycles+=','ticks+='),'}']
            lines += [f'ticks+={sum(i["cycles"] for i in seq)};COUNT({len(seq)});refresh+={sum(i["rfetch"] for i in seq)};']
            last=seq[-1];b=native_body(last);after=last['next']
            if 'z->pc' not in b:lines.append(link(after))
            else:
                targets=set(int(x,16) for x in re.findall(r'z->pc=(?:z->wz=)?0x([0-9a-fA-F]{4})',b))
                if 'z->pc=z->wz;' in b:targets.update(int(x,16) for x in re.findall(r'z->wz=0x([0-9a-fA-F]{4})',b))
                if len(targets)==1:
                    t=next(iter(targets));lines += [f'if(z->pc==0x{t:04x}){{'+link(t)+'}',link(after)]
                else:lines.append('goto dispatch;')
            lines.append('}')
        # Profile-driven native C loops. Complete iterations only; the precise
        # path below still handles the last partial iteration at IRQ/deadline.
        # Recover the complete sprite-list rectangle builders, including the
        # two untouched bytes per sprite and the stack residue of the last row.
        if pc in (0x04bc,0x04e1):
            saved=pc==0x04bc;period=390 if saved else 306;stride=6 if saved else 32;ops=47 if saved else 39
            after=0x04cb if saved else 0x04f4
            lines += ['if(ticks<deadline && !z->ei_delay && !(m->irq_pending&&z->iff1) && z->b==6 && z->sp>=0xc002 && z->sp<=0xd000){',
                'unsigned left=z->c?z->c:256,available=deadline-ticks;',
                f'unsigned n=available>=left*{period}?left:available/{period};',
                f'unsigned src=get_hl(z),dst=get_de(z),span=n*{stride};uint8_t last;',
                'if(n && (z->sp<=src || z->sp-2U>=src+span) && rygar_sprite_rows(m,src,dst,n,'+str(stride)+',&last)){',
                f'uint8_t count=z->c-n;set_hl(z,src+span);set_de(z,dst+n*8);z->c=count;ticks+=n*{period};COUNT(n*{ops});',
                f'z->r=(z->r&128)|((z->r+n*{ops})&127);']
            if saved:
                lines += ['uint8_t old_flags=z->f;uint8_t previous=(uint8_t)(count+1);',
                    'uint8_t stacked=n==1?old_flags:(old_flags&FC)|sz53(previous)|FN|((previous&15)==15?FH:0)|(previous==127?FP:0);',
                    'm->ram[z->sp-0xc002]=stacked;m->ram[z->sp-0xc001]=z->a;',
                    'z->f=(old_flags&FC)|sz53(count)|FN|((count&15)==15?FH:0)|(count==127?FP:0);',
                    '#ifndef RYGAR_NATIVE_LOGIC','m->writes+=n*18;','#endif',
                    f'if(n==left){{ticks-=5;z->wz=((uint16_t)last<<8)|((dst+n*8-2)&255);{link(after)}}}']
            else:
                lines += ['uint16_t de=dst+n*8;m->ram[z->sp-0xc002]=de;m->ram[z->sp-0xc001]=de>>8;',
                    'z->a=last;z->f=sz53(count)|FN|((count&15)==15?FH:0)|(count==127?FP:0);',
                    '#ifndef RYGAR_NATIVE_LOGIC','m->writes+=n*8;','#endif',
                    f'if(n==left){{ticks-=5;z->wz=src+(n-1)*32+7;{link(after)}}}']
            lines += [f'z->wz=0x{pc:04x};','}}']
        if pc in (0x04bc,0x04e1):
            saved=pc==0x04bc;period=60 if saved else 39;ops=7 if saved else 5
            after=0x04c4 if saved else 0x04e7
            expected='f5' if saved else '7e'
            assert ins['bytes']==expected
            guard='z->sp>=0xc002 && z->sp<=0xd000 && (z->sp<=src || z->sp-2U>=src+n) && (z->sp<=dst || z->sp-2U>=dst+n)' if saved else '1'
            lines += ['if(ticks<deadline && !z->ei_delay && !(m->irq_pending&&z->iff1)){',
                f'unsigned left=z->b?z->b:256,available=deadline-ticks,n=available>=left*{period}?left:available/{period};',
                'if(n>left)n=left;unsigned src=get_hl(z),dst=get_de(z);uint8_t last;',
                f'if(n && ({guard}) && rygar_copy_span(m,src,dst,n,&last)){{']
            if saved:
                lines += ['write16(m,z->sp-2,get_af(z));',
                    '#ifndef RYGAR_NATIVE_LOGIC','m->writes+=(n-1)*2;','#endif']
            else:lines.append('z->a=last;')
            lines += [f'set_hl(z,src+n);set_de(z,dst+n);z->b-=n;ticks+=n*{period};COUNT(n*{ops});',
                f'z->r=(z->r&128)|((z->r+n*{ops})&127);',
                f'if(n==left){{ticks-=5;z->wz=((uint16_t)last<<8)|((dst+n)&255);{link(after)}}}',
                f'z->wz=0x{pc:04x};','}}']
        if pc==0x655d:
            # Skip complete inactive actor rows, including the six stack bytes
            # left by PUSH/POP. Active actors and partial IRQ/deadline rows use
            # the exact instruction path below. Stack/actor aliases are excluded.
            lines += ['if(ticks<deadline && !z->ei_delay && !(m->irq_pending&&z->iff1) && z->sp>=0xc006 && z->sp<=0xd000){',
                'unsigned left=z->b?z->b:256,n=(deadline-ticks)/191;if(n>left)n=left;',
                'unsigned base=z->ix,stride=get_de(z);',
                'if(n && (stride==32||stride==48) && base>=0xc000 && base+(n-1)*stride<0xd000 &&',
                '(z->sp<=base || z->sp-6U>base+(n-1)*stride)){',
                'unsigned done=0;while(done<n && !(m->ram[base+done*stride-0xc000]&0xc1))done++;',
                'if(done){unsigned last=base+(done-1)*stride;z->b-=done;',
                'm->ram[z->sp-0xc002]=z->c;m->ram[z->sp-0xc001]=(uint8_t)(z->b+1);',
                'm->ram[z->sp-0xc004]=z->e;m->ram[z->sp-0xc003]=z->d;',
                'm->ram[z->sp-0xc006]=0x79;m->ram[z->sp-0xc005]=0x65;',
                'set_hl(z,0x6579);z->f=FZ|FP;z->ix=add16(z,last,stride);',
                '#ifndef RYGAR_NATIVE_LOGIC','m->writes+=done*6;','#endif',
                'ticks+=done*191;COUNT(done*15);z->r=(z->r&128)|((z->r+done*19)&127);',
                'if(done==left){ticks-=5;'+link(0x657f)+'}',
                'z->wz=0x655d;','}}}']
        if pc==0x7041:
            # Empty collision slots: preserve IY arithmetic, flags and the DE
            # word left on the stack, with exact exits at IRQ/deadline edges.
            lines += ['if(ticks<deadline && !z->ei_delay && !(m->irq_pending&&z->iff1) && z->sp>=0xc002 && z->sp<=0xd000){',
                'unsigned left=z->b?z->b:256,n=(deadline-ticks)/91;if(n>left)n=left;unsigned base=z->iy;',
                'if(n && base>=0xc000 && base+(n-1)*8+2<0xd000 && (z->sp<=base || z->sp-2U>base+(n-1)*8+2)){',
                'unsigned done=0;while(done<n && !(m->ram[base+done*8+2-0xc000]&4))done++;',
                'if(done){m->ram[z->sp-0xc002]=z->e;m->ram[z->sp-0xc001]=z->d;',
                'z->b-=done;z->f=FZ|FP;z->iy=add16(z,base+(done-1)*8,8);',
                '#ifndef RYGAR_NATIVE_LOGIC','m->writes+=done*2;','#endif',
                'ticks+=done*91;COUNT(done*7);z->r=(z->r&128)|((z->r+done*9)&127);',
                'if(done==left){ticks-=5;'+link(0x708b)+'}',
                'z->wz=0x7041;','}}}']
        if pc in (0x6ff8,0x7006):
            # ROM table scan: batch only complete unsuccessful iterations.
            # A match and the final partial iteration retain their original path.
            after=0x6ffe if pc==0x6ff8 else 0x700c
            lines += ['if(ticks<deadline && !z->ei_delay && !(m->irq_pending&&z->iff1)){',
                'unsigned left=z->b?z->b:256,n=(deadline-ticks)/33;if(n>left)n=left;',
                'unsigned src=get_hl(z);if(n && src+n<=0xc000){',
                'unsigned done=0;while(done<n && m->rom[src+done]!=z->a)done++;',
                'if(done){alu(z,7,m->rom[src+done-1]);set_hl(z,src+done);z->b-=done;',
                'ticks+=done*33;COUNT(done*4);z->r=(z->r&128)|((z->r+done*4)&127);',
                f'if(done==left){{ticks-=5;if(done>1)z->wz=0x{pc:04x};'+link(after)+'}',
                f'z->wz=0x{pc:04x};','}}}']
        if pc==0x3fbc:
            # Recover the palette component accumulator/packer. EX (SP),HL
            # temporarily switches between a 3-byte work buffer and 2-byte RGB.
            # Keep forward aliasing of source/work/palette reads; only the stack
            # word is deferred, so it must not alias the source/work spans.
            lines += ['if(ticks<deadline && !z->ei_delay && !(m->irq_pending&&z->iff1) && z->sp>=0xc000 && z->sp<=0xcffe){',
                'unsigned left=z->b?z->b:256,n=(deadline-ticks)/326;if(n>left)n=left;',
                'unsigned src=get_de(z),work=get_hl(z),palette=read16(m,z->sp);',
                'if(n && work>=0xc000 && work+n*3<=0xd000 && palette>=0xe800 && palette+n*2<=0xf000 &&',
                '((src<0xc000 && src+n*2<=0xc000)||(src>=0xc000 && src+n*2<=0xf000)||(src>=0xf000 && src+n*2<=0xf800)) &&',
                '(z->sp+2U<=work || z->sp>=work+n*3) && (z->sp+2U<=src || z->sp>=src+n*2)){',
                'uint8_t packed=0,high=0;for(unsigned j=0;j<n;j++){',
                'uint8_t red=rygar_read(m,src)+rygar_read(m,work);rygar_write(m,work,red);rygar_write(m,palette,red>>4);',
                'uint8_t green=(rygar_read(m,src+1)>>4)+rygar_read(m,work+1);rygar_write(m,work+1,green);high=green&0xf0;',
                'uint8_t blue=(rygar_read(m,src+1)&15)+rygar_read(m,work+2);rygar_write(m,work+2,blue);',
                'packed=(blue>>4)+high;rygar_write(m,palette+1,packed);src+=2;work+=3;palette+=2;}',
                'm->ram[z->sp-0xc000]=palette;m->ram[z->sp-0xbfff]=palette>>8;',
                '#ifndef RYGAR_NATIVE_LOGIC','m->writes+=n*8;','#endif',
                'set_hl(z,work);set_de(z,src);z->b-=n;z->c=high;z->a=packed;z->f=sz53(packed);',
                'ticks+=n*326;COUNT(n*39);z->r=(z->r&128)|((z->r+n*51)&127);',
                'if(n==left){ticks-=5;z->wz=work;'+link(0x3ff2)+'}',
                'z->wz=0x3fbc;','}}']
        if pc in (0x1068,0x108e):
            lines += ['if(ticks<deadline && !z->ei_delay && !(m->irq_pending&&z->iff1)){',
                'unsigned left=get_bc(z)?get_bc(z):65536,n=(deadline-ticks)/42;if(n>left)n=left;',
                'unsigned dst=get_hl(z);if(n && dst>=0xc000 && dst+n<=0xf000){',
                'for(unsigned j=0;j<n;j++)rygar_write(m,dst+j,0);set_hl(z,dst+n);set_bc(z,get_bc(z)-n);',
                'z->a=z->b|z->c;z->f=sz53p(z->a);ticks+=n*42;COUNT(n*6);z->r=(z->r&128)|((z->r+n*6)&127);',
                f'if(n==left){{ticks-=5;if(n>1)z->wz=0x{pc:04x};'+link(0x1070 if pc==0x1068 else 0x1096)+'}',
                f'z->wz=0x{pc:04x};','}}']
        if pc==0x0e71:
            lines += ['if(ticks<deadline && !z->ei_delay && !(m->irq_pending&&z->iff1) && z->sp>=0xc002 && z->sp<=0xd000){',
                'unsigned left=z->b?z->b:256,n=(deadline-ticks)/195;if(n>left)n=left;unsigned src=get_hl(z);',
                'if(n && src>=0xd000 && src+n<=0xe000){unsigned done=0;uint8_t last=0;',
                'while(done<n){uint8_t v=m->ram[src+done-0xc000];if(v==120||v==102||v==198||v==197||v==199||v==202)break;last=v;done++;}',
                'if(done){z->b-=done;set_hl(z,src+done);set_de(z,32);z->a=last;alu(z,7,202);',
                'm->ram[z->sp-0xc002]=z->c;m->ram[z->sp-0xc001]=(uint8_t)(z->b+1);',
                '#ifndef RYGAR_NATIVE_LOGIC','m->writes+=done*2;','#endif',
                'ticks+=done*195;COUNT(done*25);z->r=(z->r&128)|((z->r+done*25)&127);',
                'if(done==left){ticks-=5;z->wz=0x0eac;'+link(0x0eaf)+'}',
                'z->wz=0x0e71;','}}}']
        if pc==0x1150:
            lines += ['if(!z->ei_delay && !(m->irq_pending&&z->iff1) && z->iy>=0xc000 && z->iy<0xf000){',
                'while(ticks<deadline && deadline-ticks>=107){',
                'uint16_t dst=z->ix+get_bc(z);if(dst<0xc000 || dst>=0xf000)break;',
                'z->ix=dst;rygar_write(m,dst,z->a);uint8_t next=z->a+1,wrap=next==176;',
                'z->a=wrap?128:next;uint8_t value=rygar_read(m,z->iy);',
                'z->f=next<176?FC:0;value=dec8(z,value);rygar_write(m,z->iy,value);',
                '#ifndef RYGAR_NATIVE_LOGIC','m->writes++;','#endif',
                'ticks+=105+wrap*2;COUNT(8+wrap);z->r=(z->r&128)|((z->r+11+wrap)&127);',
                'z->wz=z->iy;if(!value){ticks-=5;'+link(0x1164)+'}',
                'z->wz=0x1150;','}}']
        if pc in (0x61c5,0x619a):
            double=pc==0x619a;period=56 if double else 39;ops=9 if double else 6
            lines += ['if(ticks<deadline && !z->ei_delay && !(m->irq_pending&&z->iff1)){',
                f'unsigned left=get_bc(z)?get_bc(z):65536,available=deadline-ticks,n=available/{period};',
                'if(n>left)n=left;unsigned dst=get_hl(z);'+('unsigned other=get_de(z);' if double else ''),
                'if(n && dst>=0xc000 && dst+n<=0xf000'+(' && other>=0xc000 && other+n<=0xf000' if double else '')+'){',
                'for(unsigned j=0;j<n;j++){rygar_write(m,dst+j,'+('0' if double else 'z->d')+');'+('rygar_write(m,other+j,0);' if double else '')+'}',
                'set_hl(z,dst+n);'+('set_de(z,other+n);' if double else '')+'set_bc(z,get_bc(z)-n);z->a=z->b|z->c;z->f=sz53p(z->a);',
                f'ticks+=n*{period};COUNT(n*{ops});z->r=(z->r&128)|((z->r+n*{ops})&127);',
                ('z->wz=(other+n)&255;' if double else ''),
                f'if(n==left){{ticks-=5;'+('' if double else f'if(n>1)z->wz=0x{pc:04x};')+link(0x61a4 if double else 0x61cc)+'}',
                f'z->wz=0x{pc:04x};','}}']
        if ins['bytes']=='edb0':
            lines += ['if(ticks<deadline && !z->ei_delay && !(m->irq_pending&&z->iff1)){',
                'unsigned left=get_bc(z)?get_bc(z):65536,available=deadline-ticks,n=available>=left*21?left:available/21;',
                'if(n>left)n=left;unsigned src=get_hl(z),dst=get_de(z);uint8_t last;',
                'if(n && rygar_copy_span(m,src,dst,n,&last)){',
                'set_hl(z,src+n);set_de(z,dst+n);set_bc(z,get_bc(z)-n);ticks+=n*21;COUNT(n);',
                'z->r=(z->r&128)|((z->r+n*2)&127);',
                f'if(n==left){{ticks-=5;last+=z->a;z->f=(z->f&(FS|FZ|FC))|(last&FX)|((last&2)<<4);if(n>1)z->wz=0x{pc+1:04x};{link(nextpc)}}}',
                f'z->wz=0x{pc+1:04x};z->f=(z->f&(FS|FZ|FC))|FP|((0x{pc:04x}>>8)&(FY|FX));','}}']
        # Constant, proven wait loops; no runtime ROM fetch or decoding.
        if pc==0xf6b and ins['bytes']=='cb7e':
            lines += ['if(ticks<deadline && z->iff1 && !z->ei_delay && !m->irq_pending && get_hl(z)==0xc027 && !(m->ram[0x27]&128)){',
                'uint32_t n=(deadline-ticks)/24;if(n){ticks+=n*24;COUNT(n*2);z->r=(z->r&128)|((z->r+n*3)&127);z->wz=0x0f6b;z->f=(z->f&FC)|FH|FX|FZ|FP;}}']
        elif pc==0x627f and ins['bytes']=='3a80c9':
            lines += ['if(ticks<deadline && z->iff1 && !z->ei_delay && !m->irq_pending && m->ram[0x980]!=z->b){',
                'uint32_t n=(deadline-ticks)/29;if(n){ticks+=n*29;COUNT(n*3);z->r=(z->r&128)|((z->r+n*3)&127);z->wz=0x627f;z->a=m->ram[0x980];alu(z,7,z->b);}}']
        elif pc==0x6268 and ins['bytes']=='3a80c9':
            lines += ['if(ticks<deadline && z->iff1 && !z->ei_delay && !m->irq_pending && m->ram[0x980]==z->c){',
                'uint32_t n=(deadline-ticks)/29;if(n){ticks+=n*29;COUNT(n*3);z->r=(z->r&128)|((z->r+n*3)&127);z->wz=0x6268;z->a=z->c;z->f=FZ|FN|(z->c&(FY|FX));}}']
        lines += [f'if(ticks>=deadline){{z->pc=0x{pc:04x};goto service;}}',
            f'z->r=(z->r&128)|((z->r+{ins["rfetch"]})&127);',
            '']
        if pc==0x2baa:lines+=['#if !defined(RYGAR_NATIVE_LOGIC) || defined(RYGAR_TEST_INPUTS) || defined(RYGAR_DIAGNOSTIC_ROUND)','rygar_test_before_opcode(m,0x2baa);','#endif']
        if control:lines.append(f'z->pc=0x{nextpc:04x};')
        if 'z->r' in body:lines.append('z->r=(z->r&128)|(refresh&127);')
        lines += [body.replace('z->cycles+=','ticks+='),f'ticks+={ins["cycles"]};COUNT(1);']
        if 'z->r' in body:lines.append('refresh=z->r;')
        # Pending IRQ cannot change between scheduler events. Only EI/RETI can
        # make it acknowledgeable; EI then gets exactly one delayed instruction.
        if 'z->ei_delay=1' in body:
            lines.append(f'z->pc=0x{nextpc:04x};goto service;')
        elif 'z->iff1=' in body:
            lines.append('if(m->irq_pending && z->iff1){'+('' if control else f'z->pc=0x{nextpc:04x};')+'goto service;}')
        if 'z->halted=1' in body:lines.append('goto service;')
        elif not control:lines.append(link(nextpc))
        else:
            targets=set(int(x,16) for x in re.findall(r'z->pc=(?:z->wz=)?0x([0-9a-fA-F]{4})',body))
            if 'z->pc=z->wz;' in body:
                targets.update(int(x,16) for x in re.findall(r'z->wz=0x([0-9a-fA-F]{4})',body))
            if len(targets)==1 and pc<0xc000:
                target=next(iter(targets));lines.append(f'if(z->pc==0x{target:04x}){{{link(target)}}}')
                lines.append(link(nextpc))
            else:lines.append('goto dispatch;');indirect_sites+=1
        lines.append('}')
    lines += ['finish:z->cycles=origin+ticks;z->r=(z->r&128)|(refresh&127);SAVE_COUNT();return 0;','}', '#undef COUNT','#undef SAVE_COUNT']
    source='\n'.join(lines)+'\n'
    source=re.sub(r'z->r=\(z->r&128\)\|\(\(z->r\+(.+?)\)&127\);',r'refresh+=\1;',source)
    return source,dict(fused_blocks=len(fused),fused_instructions=sum(map(len,fused.values())),instructions=len(instructions),direct_edges=direct_edges,indirect_branch_sites=indirect_sites,
        runtime_instruction_decoder=False,step_fallback=False,inline_memory=True,local_cycle_bits=32,local_refresh_counter=True)
