/* Diagnostic pad driver, shared by PC and SH-2. Never changes game RAM. */
#ifndef RYGAR_PLAYTHROUGH_TEST_H
#define RYGAR_PLAYTHROUGH_TEST_H
#include "engine/z80.h"
typedef struct {unsigned scroll,round,stuck;} rygar_playthrough_driver_t;
static inline void rygar_playthrough_pad(rygar_machine_t *m,unsigned frame,rygar_playthrough_driver_t *d)
{
 unsigned scroll=m->video[0]+256*m->video[1],round=m->ram[0x104];
 if(scroll==d->scroll&&round==d->round)d->stuck++;else d->stuck=0;
 d->scroll=scroll;d->round=round;
 static const unsigned moves[]={2,8,2,10,1,8,4,2,9,8,2,4};
 m->inputs[4]=0;m->inputs[0]=d->stuck>180?moves[(d->stuck/120)%12]:2;
 m->inputs[1]=(frame%12<8?1:0)|(frame%37<5?2:0);
 if(round==8||round==22)m->inputs[0]=6;
}
#endif
