/* Resident original-ROM PCM effects. SCSP performs playback and mixing. */
#include <yaul.h>
#include <string.h>
#include "effects.h"
#include "music_config.h"
#define SLOT(n,r) (*(volatile uint16_t *)(0x25B00000UL+(n)*0x20+(r)))
#define VOICES 8
static struct {uint32_t mask,until,age,start,length,loop,started_frame;uint16_t control;uint8_t code,active;} voices[VOICES];
static uint32_t frame,age;
#if RYGAR_MUSIC_TEST == 4
static volatile struct {uint32_t magic[2],shots,last_mapped,channel0_left,flags;} shot_probe={.magic={0x52594753,0x484f5421}};
#endif
static uint8_t flags;
static unsigned paused;
static volatile struct {
 uint32_t magic[2],received,started,stopped,stolen,active,peak_active,bank_bytes,last_command,error;
} effects_probe={.magic={0x52594753,0x46455052},.bank_bytes=RYGAR_SFX_BANK_BYTES};
_Static_assert(RYGAR_SFX_BANK_BYTES<=RYGAR_SFX_BANK_LIMIT,"Effects exceed sound RAM budget");
void rygar_effects_load(const void *bank)
{
 smpc_smc_sndoff_call();
 for(unsigned n=0;n<32;n++)SLOT(n,0)=0;
 SLOT(0,0)=0x1000;
 /* The boot ROM leaves a DSP program writing its ring buffer in sound RAM
  * (30000..3FFFF on the tested BIOS). This port mixes slots/CD directly and
  * has no DSP program: stop its memory writes before uploading resident PCM. */
 volatile uint16_t *dsp_program=(volatile uint16_t *)0x25B00800UL;
 for(unsigned i=0;i<0x400/2;i++)dsp_program[i]=0;
 /* Drain pending DSP memory writes before touching any possible ring address.
  * user_init has already configured FRT /128; 32 ticks exceed six samples. */
 uint16_t dsp_stop=cpu_frt_count_get();
 while((uint16_t)(cpu_frt_count_get()-dsp_stop)<32){}
 const uint16_t *src=bank;volatile uint16_t *dst=(volatile uint16_t *)0x25A00000UL;
 for(unsigned i=0;i<(RYGAR_SFX_BANK_BYTES+1)/2;i++)dst[i]=src[i];
}
static void stop(unsigned slot)
{
 voices[slot].control&=~0x0800;
 SLOT(slot,0)=voices[slot].control;
 voices[slot].active=0;effects_probe.stopped++;
}
void rygar_effects_update(void)
{
 if(paused)return;
 frame++;unsigned count=0;bool changed=false;
 for(unsigned i=0;i<VOICES;i++) {
  if(voices[i].active && voices[i].until!=0xffffffff && frame>=voices[i].until){stop(i);changed=true;}
  if(voices[i].active)count++;
 }
 if(changed)SLOT(0,0)=0x1000|voices[0].control;
 effects_probe.active=count;if(count>effects_probe.peak_active)effects_probe.peak_active=count;
}
void rygar_effects_command(uint8_t code)
{
 effects_probe.received++;
#if RYGAR_MUSIC_TEST == 4
 unsigned is_shot=code==0x10;
#endif
 if(code>=0xf8){flags|=1<<(code&7);return;}
 if(code==0) {
  for(unsigned i=0;i<VOICES;i++)if(voices[i].active)stop(i);
  SLOT(0,0)=0x1000|(voices[0].control&~0x0800);return;
 }
 if(code>=5&&code<0x30)flags&=127;
 static const uint8_t hit[8]={0x02,0x1c,0x02,0x1c,0x1b,0x1d,0x1b,0x1d};
 /* US set 1: sound-ROM 01EB jumps directly to 0260/01FF. The alternate
  * shot table at 02CD is unreachable; only hit command 02 uses power flags.
  * Keep shot 10 on channels 0..3 so it cancels the previous channel-0 chirp. */
 if(code==2)code=hit[flags&7];
 if(code>=64 || (code>=0x30&&code!=0x3e))return;
 const rygar_effect_t *effect=&rygar_effects[code];
 if(!effect->mask && !effect->length)return;
 for(unsigned i=0;i<VOICES;i++)if(voices[i].active && (voices[i].mask&effect->mask))stop(i);
 if(!effect->length) {SLOT(0,0)=0x1000|voices[0].control;return;}
#if RYGAR_MUSIC_TEST == 4
 if(is_shot) {
  shot_probe.shots++;shot_probe.last_mapped=code;shot_probe.flags=flags;
  for(unsigned i=0;i<VOICES;i++)if(voices[i].active && (voices[i].mask&1))shot_probe.channel0_left++;
 }
#endif
 unsigned slot=VOICES;
 for(unsigned i=0;i<VOICES;i++)if(!voices[i].active){slot=i;break;}
 if(slot==VOICES) {
  slot=0;for(unsigned i=1;i<VOICES;i++)if(voices[i].age<voices[slot].age)slot=i;
  stop(slot);effects_probe.stolen++;
 }
 /* Key-off before changing a slot's addresses; key-execute updates all voices. */
 SLOT(slot,0)=0x1000|(voices[slot].control&~0x0800);
 uint16_t control=0x0810|((effect->offset>>16)&15);
 if(effect->loop!=0xffffffff)control|=0x20;
 SLOT(slot,0x02)=effect->offset;
 SLOT(slot,0x04)=effect->loop==0xffffffff?0:effect->loop;
 SLOT(slot,0x06)=effect->length;
 SLOT(slot,0x08)=0x001f;SLOT(slot,0x0a)=0x001f;
 SLOT(slot,0x0c)=effect->level;SLOT(slot,0x0e)=0;
 SLOT(slot,0x10)=effect->pitch;SLOT(slot,0x12)=0;
 SLOT(slot,0x14)=0;SLOT(slot,0x16)=7<<13;
 voices[slot].start=effect->offset;voices[slot].length=effect->length;
 voices[slot].loop=effect->loop;voices[slot].started_frame=frame;
 voices[slot].control=control;voices[slot].mask=effect->mask;
 voices[slot].until=effect->loop!=0xffffffff?0xffffffff:frame+(effect->length*60+effect->rate-1)/effect->rate;
 voices[slot].age=++age;voices[slot].active=1;voices[slot].code=code;
 SLOT(slot,0)=0x1000|control;
 effects_probe.started++;effects_probe.last_command=code;
}

void rygar_effects_pause(unsigned value)
{
 if(value==paused)return;
 paused=value;
 for(unsigned i=0;i<VOICES;i++) {
  if(value) {
   SLOT(i,0x16)=0;SLOT(i,0)=voices[i].control&~0x0800;
  } else if(voices[i].active) {
   const rygar_effect_t *e=&rygar_effects[voices[i].code];
   unsigned pos=(frame-voices[i].started_frame)*e->rate/60;
   unsigned length=voices[i].length,loop=voices[i].loop;
   if(loop!=0xffffffff && pos>=loop)pos=loop;
   if(pos>=length){voices[i].active=0;voices[i].control&=~0x0800;continue;}
   unsigned start=voices[i].start+pos;length-=pos;
   if(loop!=0xffffffff)loop-=pos;
   voices[i].start=start;voices[i].length=length;voices[i].loop=loop;voices[i].started_frame=frame;
   voices[i].until=loop!=0xffffffff?0xffffffff:frame+(length*60+e->rate-1)/e->rate;
   voices[i].control=0x0810|((start>>16)&15)|(loop!=0xffffffff?0x20:0);
   SLOT(i,0x02)=start;SLOT(i,0x04)=loop==0xffffffff?0:loop;SLOT(i,0x06)=length;
   SLOT(i,0x16)=7<<13;SLOT(i,0)=voices[i].control;
  }
 }
 SLOT(0,0)=0x1000|(value?voices[0].control&~0x0800:voices[0].control);
}
