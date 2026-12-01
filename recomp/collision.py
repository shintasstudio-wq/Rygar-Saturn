"""Native recovery of the six-projectile collision scan at 7014..7095.

The fast path finishes the complete routine before the next virtual event.
RAM aliases, short deadlines and unusual addresses use the existing SH-2 labels.
"""
def emit_collision_function(by_key):
    ranges=[(0x7014,0x703f),(0x7041,0x7045),(0x7047,0x704f),(0x7051,0x7056),(0x7058,0x7074),(0x7076,0x7078),(0x707a,0x7080),(0x7082,0x7089),(0x708b,0x708d),(0x7090,0x7095),(0x708f,0x708f)]
    required=[0x7014,0x7041,0x7047,0x7051,0x7058,0x7076,0x707a,0x7082,0x708b,0x7090,0x708f]
    if not all(k in by_key for k in required):return []
    assert by_key[0x7014]['bytes']=='fd2106c9' and by_key[0x7041]['bytes']=='fdcb0256'
    pieces=[]
    expected_counts=[29,2,4,3,20,3,5,5,3,5,1]
    for index,(lo,hi) in enumerate(ranges):
        items=[i for k,i in sorted(by_key.items()) if lo<=k<=hi]
        if len(items)!=expected_counts[index]:return []
        pieces.append((sum(i['cycles'] for i in items),len(items),sum(i['rfetch'] for i in items)))
    pre,bit,y1,y2,geo,neg,finish,end,miss,restore,hit=pieces
    maximum=pre[0]+6*(bit[0]+y1[0]+y2[0]+geo[0]+max(5,neg[0])+finish[0]+end[0]+5)+max(miss[0],hit[0])+restore[0]
    def step(p):return f'ticks+={p[0]};COUNT({p[1]});refresh+={p[2]};'
    lines = [f'/* Collision maximum cycles: {maximum}. Actual path checked before commit. */',
        f'if(ticks<deadline && !z->ei_delay && !(m->irq_pending&&z->iff1)){{',
        'unsigned sp=z->sp,ix=z->ix;',
        'if(sp>=0xc004 && sp+12<=0xd000 && ix>=0xc000 && ix+9<=0xd000){',
        'const uint8_t *ram=m->ram;unsigned player=ram[0x30]|((unsigned)ram[0x31]<<8);',
        'if(player>=0xc000 && player<0xd000){',
        'unsigned pool=0xc906+((ram[player-0xc000]&2)?48:0);',
        'if((sp+2<=pool || sp-4>=pool+48) && (sp+2<=ix || sp-4>=ix+9)){',
        'unsigned width=ram[sp-0xc000+1];const uint8_t *actor=ram+(ix-0xc000);',
        'unsigned target=((((unsigned)actor[6]&16)<<4)+actor[8]+32)&511;',
        'unsigned target_y=actor[7],stack_top=target,geometry=0,found=0;',
        'unsigned cost=0,operations=0,fetches=0,writes=0;',step(pre),
        'for(unsigned row=0;row<6;row++){const uint8_t *p=ram+(pool-0xc000)+row*8;',step(bit),
        'if(!(p[2]&4)){ticks+=5;}else{',step(y1),
        'unsigned high=(uint8_t)(p[6]+30);if(high<target_y){ticks+=5;}else{',step(y2),
        'unsigned low=(uint8_t)(high-60);if(low>=target_y){ticks+=5;}else{',step(geo),
        'unsigned position=(((((unsigned)p[5]&16)<<4)+p[7]+32)&511),distance;',
        'if(position>=target){distance=position-target;ticks+=5;}else{distance=target-position-1;',step(neg),'}',
        'geometry=1;stack_top=((6-row)<<8)|width;',
        '#ifndef RYGAR_NATIVE_LOGIC','m->writes+=6;','#endif',step(finish),
        'if(distance<width){ticks+=5;found=1;break;}',
        '}}}',step(end),'if(row<5)ticks+=5;stack_top=target;',
        '#ifndef RYGAR_NATIVE_LOGIC','m->writes+=2;','#endif','}',
        'if(found){'+step(hit)+'}else{'+step(miss)+'}',step(restore),
        'if(deadline-ticks>=cost){ticks+=cost;COUNT(operations);refresh+=fetches;',
        '#ifndef RYGAR_NATIVE_LOGIC','m->writes+=writes;','#endif',
        'unsigned off=sp-0xc000;uint8_t *dst=m->ram;',
        'if(geometry){dst[off-4]=width;dst[off-3]=0;dst[off-2]=target;dst[off-1]=target>>8;}',
        'dst[off]=stack_top;dst[off+1]=stack_top>>8;',
        'z->iy=read16(m,sp+2);set_hl(z,read16(m,sp+4));set_de(z,read16(m,sp+6));set_bc(z,read16(m,sp+8));',
        'z->a=found?1:0;z->f=found?0:(FZ|FP|FC);z->sp=sp+12;z->pc=z->wz=read16(m,sp+10);goto dispatch;',
        '}}}}}',
    ]
    # Evaluate the actual six-row path first; its worst-case cost would reject
    # safe batches near events even when all six rows are inactive. No state
    # changes until the exact cycle budget has been checked.
    import re
    result=[]
    committed=False
    for line in lines:
        if line.startswith('if(deadline-ticks>=cost)'):committed=True
        if not committed:
            line=line.replace('ticks+=','cost+=').replace('refresh+=','fetches+=')
            line=re.sub(r'COUNT\((\d+)\)',r'operations+=\1',line)
            line=line.replace('m->writes+=','writes+=')
        result.append(line)
    return result
