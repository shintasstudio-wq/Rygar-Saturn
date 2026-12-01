"""Split directly linked native C between fast RAM and separately loaded LWRAM.

The clock/context is carried unchanged over code-region handoffs. Only the hot
runner services scheduler events; cold code returns 3 at an event boundary.
Neither region decodes ROM opcodes at run time.
"""
from blocks import emit_blocks


def emit_region(instructions,cold=False,recovery_instructions=None):
    source,report=emit_blocks(instructions,fuse=True,recovery_instructions=recovery_instructions)
    name='cold' if cold else 'hot'
    if not cold:source=source.replace('#define RYGAR_INLINE_MEMORY 1','#define RYGAR_INLINE_MEMORY 1\n#define RYGAR_HOT_MEMORY 1')
    source=source.replace('#include "../z80.h"','#include "../z80.h"\n#include "../exec_context.h"')
    attr='__attribute__((section(".rygar_cold.text"),noinline)) ' if cold else ''
    source=source.replace('int rygar_run(rygar_machine_t *m,uint64_t limit) {',
        attr+f'int rygar_run_{name}(rygar_machine_t *m,uint64_t limit,rygar_exec_context_t *ctx,int resume_service) {{')
    source=source.replace('uint64_t origin=z->cycles; uint32_t ticks=0,deadline=0;',
        'uint64_t origin=ctx->origin; uint32_t ticks=ctx->ticks,deadline=ctx->deadline;')
    source=source.replace('uint32_t executed=0;','uint32_t executed=ctx->executed;')
    source=source.replace('uint32_t refresh=z->r;uint8_t dispatched_ei;unsigned key;goto service;',
        'uint32_t refresh=ctx->refresh;uint8_t dispatched_ei;unsigned key;'+
        ('(void)limit;(void)resume_service;goto dispatch;' if cold else 'if(resume_service)goto service;goto dispatch;'))
    save='ctx->origin=origin;ctx->ticks=ticks;ctx->deadline=deadline;ctx->refresh=refresh;\n#ifndef RYGAR_NATIVE_LOGIC\nctx->executed=executed;\n#endif\n'
    if cold:
        a=source.index('service:');b=source.index('dispatch:',a)
        source=source[:a]+'service:'+save+'return 3;\n'+source[b:]
        source=source.replace('__attribute__((noinline,unused))','__attribute__((noinline,unused,section(".rygar_cold.text")))')
        source=source.replace('static const uint8_t cp_flags_','static const uint8_t __attribute__((section(".rygar_cold.rodata"))) cp_flags_')
    source=source.replace('rygar_test_const_cp(',f'rygar_test_const_cp_{name}(')
    source=source.replace('default:z->ei_delay=dispatched_ei;z->error=1;z->missing_key=key;goto finish;','default:z->ei_delay=dispatched_ei;goto handoff;')
    source=source.replace('finish:z->cycles=', 'handoff:'+save+'return 2;\nfinish:z->cycles=')
    return source,report


DRIVER='''/* Generated native region dispatcher. No opcode decoder or fallback. */
#include "../z80.h"
#include "../exec_context.h"
#ifndef RYGAR_NATIVE_LOGIC
int rygar_test_const_cp_hot(z80_t *,unsigned);
int rygar_test_const_cp_cold(z80_t *,unsigned);
int rygar_test_const_cp(z80_t *z,unsigned value) {
    return rygar_test_const_cp_hot(z,value)||rygar_test_const_cp_cold(z,value);
}
#endif
int rygar_run(rygar_machine_t *m,uint64_t limit) {
    z80_t *z=&m->cpu;
    rygar_exec_context_t ctx={.origin=z->cycles,.refresh=z->r};
    int resume_service=1;
    for(;;) {
        int result=rygar_run_hot(m,limit,&ctx,resume_service);
        if(result!=2)return result;
        const uint16_t before_pc=z->pc;const uint8_t before_bank=m->bank;
        const uint64_t before_origin=ctx.origin;const uint32_t before_ticks=ctx.ticks;
        result=rygar_run_cold(m,limit,&ctx,0);
        if(result!=2&&result!=3)return result;
        if(result==2 && before_pc==z->pc && before_bank==m->bank &&
           before_origin==ctx.origin && before_ticks==ctx.ticks) {
            z->cycles=ctx.origin+ctx.ticks;z->r=(z->r&128)|(ctx.refresh&127);
#ifndef RYGAR_NATIVE_LOGIC
            z->instructions+=ctx.executed;
#endif
            z->error=1;z->missing_key=z->pc;
            if(z->pc>=0xf000&&z->pc<0xf800)z->missing_key=0x10000+m->bank*0x800+(z->pc&0x7ff);
            return 0;
        }
        resume_service=result==3;
    }
}
'''
