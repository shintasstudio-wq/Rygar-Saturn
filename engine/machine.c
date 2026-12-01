#include "z80.h"
#if !defined(RYGAR_NATIVE_LOGIC) || defined(RYGAR_TEST_INPUTS) || defined(RYGAR_DIAGNOSTIC_ROUND)
void rygar_test_before_opcode(rygar_machine_t *m,uint16_t pc) {
    if(pc!=0x2baa || !m->test_round_plus1 || m->test_round_applied)return;
    unsigned round=m->test_round_plus1-1;
    m->ram[0x104]=round;m->ram[0x162]=round;
    m->ram[0x02b]=m->rom[0x5569+(round>>2)];
    if(round)m->ram[0x02d]|=4;
    m->test_round_applied=1;
}
uint8_t rygar_test_input_read(rygar_machine_t *m,uint16_t address) {
    if(!m->input_tape)return m->inputs[address&15];
    unsigned at=m->input_pos;
    if(at+2>m->input_size || m->input_tape[at]!=(address&15)) {
        m->cpu.error=4;m->cpu.missing_key=address;return 255;
    }
    m->input_pos=at+2;return m->input_tape[at+1];
}
#endif
void rygar_reset(rygar_machine_t *m,const uint8_t *rom) {
    memset(m,0,sizeof(*m));m->rom=rom;m->bank_data=rom+0x10000;m->cpu.f=FZ;m->cpu.ix=m->cpu.iy=65535;m->next_irq=101376;
    /* MAME 0.285 defaults, probed via the memory map: DSWA 40, DSWB 80. */
    m->inputs[7]=4;m->inputs[9]=8;
    for(unsigned i=0;i<2048;i++){m->tile_dirty[i]=1;m->tile_list[i]=i;}
    for(unsigned i=0;i<1024;i++){m->palette_dirty[i]=1;m->palette_list[i]=i;}
    m->tile_count=2048;m->palette_count=1024;m->video_dirty=15;
}
uint8_t rygar_read(rygar_machine_t *m,uint16_t a) {
    if(a<0xc000)return m->rom[a];
    if(a<0xf000)return m->ram[a-0xc000];
    if(a<0xf800)return m->bank_data[(unsigned)m->bank*0x800+(a&0x7ff)];
    if(a<0xf810) {
#if defined(RYGAR_NATIVE_LOGIC) && !defined(RYGAR_TEST_INPUTS)
        return m->inputs[a&15];
#else
        return rygar_test_input_read(m,a);
#endif
    }
    return 255;
}
void rygar_write(rygar_machine_t *m,uint16_t a,uint8_t v) {
    m->writes++;
    if(a>=0xc000&&a<0xf000) {
        if(a<0xd000 || (a>=0xe000&&a<0xe800))m->ram[a-0xc000]=v;
        else if(m->ram[a-0xc000]!=v) {
            m->ram[a-0xc000]=v;rygar_video_mark(m,a);
        }
    }
    else if(a>=0xf800&&a<=0xf807) {m->video[a&7]=v;if(a==0xf806){m->sound=v;
#ifdef RYGAR_CD_AUDIO
        rygar_audio_command(v);
#endif
    }}
    else if(a==0xf808)m->bank=v>>3;
    /* ROM and watchdog writes do not alter memory. */
}
int rygar_irq(rygar_machine_t *m) {
    z80_t *z=&m->cpu;
    if(!z->iff1||z->ei_delay)return 0;
    if(z->im!=1) {z->error=3;return 0;}
    z->iff1=z->iff2=0;z->halted=0;push(m,z->pc);z->pc=z->wz=0x38;
    z->r=(z->r&128)|((z->r+1)&127);z->cycles+=13;return 1;
}

/* 6 MHz / (384 horizontal clocks * 264 lines), as configured by MAME.
 * IRQ line is held until acknowledged; multiple unacknowledged events coalesce.
 */
void rygar_poll_irq(rygar_machine_t *m) {
    while(m->cpu.cycles>=m->next_irq) {m->irq_pending=1;m->next_irq+=101376;}
    if(m->irq_pending && rygar_irq(m)) {m->irq_pending=0;m->interrupts++;}
}

/* Exact fast-forward of the observed BIT 7,(HL) / JR Z wait at 0F6B.
 * Only complete 24-cycle iterations before either the IRQ or caller deadline
 * are skipped. R, flags, WZ and the instruction counter remain exact.
 */
int rygar_fast_idle(rygar_machine_t *m,uint64_t limit) {
    z80_t *z=&m->cpu;
    if(!z->iff1 || z->ei_delay || m->irq_pending)return 0;
    unsigned cycles=0,fetches=0,operations=0;
    if(z->pc==0x0f6b && get_hl(z)==0xc027 && !(m->ram[0x27]&128)) {
        const uint8_t *p=m->rom+0x0f6b;
        if(p[0]!=0xcb||p[1]!=0x7e||p[2]!=0x28||p[3]!=0xfc)return 0;
        cycles=24;fetches=3;operations=2;
    } else if(z->pc==0x6268 && m->ram[0x980]==z->c) {
        /* LD A,(C980) / CP C / JR Z,6268. C980 changes in IRQ. */
        const uint8_t *p=m->rom+0x6268;
        if(p[0]!=0x3a||p[1]!=0x80||p[2]!=0xc9||p[3]!=0xb9||p[4]!=0x28||p[5]!=0xfa)return 0;
        cycles=29;fetches=3;operations=3;
    } else return 0;
    if(limit>m->next_irq)limit=m->next_irq;
    if(limit<=z->cycles)return 0;
    uint64_t n=(limit-z->cycles)/cycles;
    if(!n)return 0;
    z->cycles+=n*cycles;z->instructions+=n*operations;
    z->r=(z->r&128)|((z->r+n*fetches)&127);
    z->wz=z->pc;
    if(z->pc==0x0f6b)z->f=(z->f&FC)|FH|FX|FZ|FP;
    else {z->a=z->c;z->f=FZ|FN|(z->c&(FY|FX));}
    return 1;
}

/* A pit returns the invincible player to the last supported position. Screen
 * X follows the background scroll since that position; no level RAM is reset. */
void rygar_invincible_rescue(rygar_machine_t *m)
{
 unsigned p=m->ram[0x32]|((unsigned)m->ram[0x33]<<8);
 if(p<0xc000 || p+0x48>0xd000)return;
 uint8_t *a=m->ram+p-0xc000;
 unsigned scroll=m->video[0]|((unsigned)m->video[1]<<8);
 int delta=(int)((m->safe_scroll-scroll+256)&511)-256;
 int x=(int)m->safe_x+delta;
 a[7]=m->safe_valid?m->safe_y:0x70;
 a[8]=m->safe_valid?(x<16?16:x>224?224:x):0x80;
 a[0x10]=0;a[0x11]=0;
 a[1]&=~1; /* Restart the normal support/gravity test. */
 m->rescued_falls++;
}
