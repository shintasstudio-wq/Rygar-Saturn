/* Original-ROM music rendered offline; CD-DA playback, no runtime synthesis. */
#include <yaul.h>
#include <string.h>
#include "music.h"
#include "music_tracks.h"
#include "music_config.h"
#ifdef RYGAR_EFFECTS
#include "effects.h"
#endif
#define SLOT(n,r) (*(volatile uint16_t *)(0x25B00000UL+(n)*0x20+(r)))
static fad_t track_fad[100];
static uint8_t queue[256];
static uint32_t write_pos,read_pos,frame,until_check;
static int active=-1;
static bool in_loop;
static unsigned paused;
static int paused_index=-1;
static unsigned paused_offset;
static volatile struct {uint32_t magic[2],entered,resumed,index,offset,frames;} audio_pause_probe={.magic={0x52594741,0x50415553}};
static int pending=-1;
static bool pending_loop;
static unsigned attempts;
static unsigned pending_offset,started_offset,started_frame;
static struct {int index;unsigned offset;bool valid;} suspended;
static volatile struct {
 uint32_t magic[2],saved,resumed,last_index,last_offset;
} pause_probe={.magic={0x52594750,0x41555345}};
static volatile struct {
 uint32_t magic[2],frames,received,plays,stops,loops,overflows,error,command,track,return_code,last_status,last_fad,retries;
} music_probe={.magic={0x5259474d,0x55534943}};
static void enqueue(uint8_t code)
{
 music_probe.received++;
 if(write_pos-read_pos==sizeof(queue)){music_probe.overflows++;return;}
 queue[write_pos++&255]=code;
}
void rygar_audio_command(uint8_t code)
{
#if !RYGAR_MUSIC_TEST
 enqueue(code);
#else
 (void)code;
#endif
}
void rygar_music_init(void)
{
 smpc_smc_sndoff_call();
 for(unsigned slot=0;slot<32;slot++)for(unsigned r=0;r<0x20;r+=2)SLOT(slot,r)=0;
 SLOT(0,0)=0x1000;
 *(volatile uint16_t *)0x25B00400UL=0x020f;
 /* External CD stereo input, centred at mixer slots 16/17. */
 SLOT(16,0x16)=(7<<5)|0x0f;SLOT(17,0x16)=(7<<5)|0x1f;
 uint8_t status;uint16_t size;
 int result=cd_block_cmd_toc_get(&status,&size);
 if(result){music_probe.error=1;music_probe.return_code=result;return;}
 uint16_t toc[204];memset(toc,0xff,sizeof(toc));
 volatile uint16_t *dtr=(volatile uint16_t *)0x25890000UL;
 for(unsigned i=0;i<size;i++){uint16_t value=*dtr;if(i<204)toc[i]=value;}
 cd_block_cmd_data_transfer_end();
 for(unsigned t=1;t<100;t++) {
  uint32_t e=((uint32_t)toc[(t-1)*2]<<16)|toc[(t-1)*2+1];
  if(e!=0xffffffff && !(e&0x40000000U))track_fad[t]=e&0xffffff;
 }
}
static void play_from(unsigned index,bool loop,unsigned offset)
{
 const rygar_music_track_t *song=&rygar_music_tracks[index];
 unsigned track=index+2;
 if(!track_fad[track]){music_probe.error=2;music_probe.track=track;return;}
 if(offset>=song->sectors)offset=song->intro;
 fad_t start=track_fad[track]+(loop?song->intro:offset);
 unsigned length=loop?song->loop:song->sectors-offset;
 int result=cd_block_cmd_disk_play(loop?0x0f:0,start,length);
 music_probe.return_code=result;
 if(result){music_probe.error=3;pending=index;pending_loop=loop;pending_offset=offset;return;}
 music_probe.error=0;pending=-1;attempts=0;
 active=index;in_loop=loop;started_offset=loop?song->intro:offset;started_frame=frame;
 until_check=frame+(length*60+74)/75;
 music_probe.plays++;music_probe.command=index+0x30;music_probe.track=track;
 if(loop)music_probe.loops++;
}
static void play(unsigned index,bool loop){play_from(index,loop,0);}
static bool is_pickup(unsigned index){return index==9||index==15;}
static void save_background(void)
{
 if(active<0||is_pickup(active)||!rygar_music_tracks[active].loop)return;
 const rygar_music_track_t *song=&rygar_music_tracks[active];
 unsigned offset=started_offset+(frame-started_frame)*75/60;
 if(in_loop)offset=song->intro+(offset-song->intro)%song->loop;
 if(offset>=song->sectors)offset=song->intro;
 cd_block_status_t status;
 if(!cd_block_cmd_status_get(&status) && status.fad>=track_fad[active+2] &&
    status.fad<track_fad[active+2]+song->sectors)offset=status.fad-track_fad[active+2];
 suspended.index=active;suspended.offset=offset;suspended.valid=true;
 pause_probe.saved++;pause_probe.last_index=active;pause_probe.last_offset=offset;
}
void rygar_music_update(void)
{
 if(paused){audio_pause_probe.frames++;return;}
 frame++;music_probe.frames=frame;
#ifdef RYGAR_EFFECTS
 rygar_effects_update();
#endif
#if RYGAR_MUSIC_TEST == 1
 if(frame==100)enqueue(0x31);
 if(frame==2500)enqueue(0x33);
 if(frame==2900)enqueue(0x36);
#elif RYGAR_MUSIC_TEST == 2
 if(frame==100)enqueue(0x31);
 if(frame==400||frame==1100)enqueue(0x3f);
 if(frame==1800)enqueue(0x39);
 if(frame==2500)enqueue(0x3f);
 if(frame==2600)enqueue(0x33); /* New stage cancels a pending pickup return. */
#elif RYGAR_MUSIC_TEST == 4
 if(frame==60)enqueue(0x33);
 if(frame==120)enqueue(0x10);
 if(frame==160)enqueue(0xf8);
 if(frame==162)enqueue(0x3f);
 if(frame==220)enqueue(0x10);
 if(frame==280)enqueue(0x23);
 if(frame==330)enqueue(0x34);
 if(frame==360)enqueue(0x23);
 if(frame==362)enqueue(0x10);
 if(frame==410)enqueue(0x10);
 if(frame==420)enqueue(0x02);
 if(frame==450)enqueue(0x10);
 if(frame==520)enqueue(0x02);
#elif RYGAR_MUSIC_TEST == 3
 if(frame==100)enqueue(0x01);
 if(frame==220)enqueue(0x02);
 if(frame==280)enqueue(0x03);
 if(frame==340)enqueue(0x04);
 if(frame==400)enqueue(0x05);
 if(frame==550)enqueue(0x06);
 if(frame==650)enqueue(0x07);
 if(frame==700)enqueue(0x08);
 if(frame==900)enqueue(0x0c);
 if(frame==1100)enqueue(0x33);
 if(frame==1150)enqueue(0x02);
 if(frame==1200)enqueue(0x03);
 if(frame==1300)enqueue(0x3f);
 if(frame==1700)enqueue(0x3e);
 if(frame==1900)enqueue(0x26);
 if(frame==2500)enqueue(0x29);
 if(frame==2800)enqueue(0x00);
#endif
 int requested=-2;
 while(read_pos!=write_pos) {
  uint8_t code=queue[read_pos++&255];
#ifdef RYGAR_EFFECTS
  rygar_effects_command(code);
#endif
#if RYGAR_MUSIC_TEST == 4
  /* Isolate SCSP output; still deliver original music commands to its selector. */
  if(code>=0x30)continue;
#endif
  if(code==0)requested=-1;
  /* 3E is the digital sample command, reserved for the SCSP effects path. */
  else if(code>=0x30&&code<=0x3f&&code!=0x3e)requested=code-0x30;
 }
 if(requested==-1) {
  if(active>=0) {
   int result=cd_block_cmd_disk_seek(0);music_probe.return_code=result;
   if(result)music_probe.error=4;
   music_probe.stops++;
  }
  active=-1;pending=-1;suspended.valid=false;music_probe.command=0;music_probe.track=0;
 } else if(requested>=0) {
  if(is_pickup(requested))save_background();else suspended.valid=false;
  /* Cancel an infinite hardware repeat before changing its play range. */
  if(in_loop)cd_block_cmd_disk_seek(0);
  pending=-1;attempts=0;play(requested,false);
 }
 if(pending>=0 && (frame&7)==0 && attempts<120) {
  unsigned index=pending,offset=pending_offset;bool loop=pending_loop;
  attempts++;music_probe.retries++;play_from(index,loop,offset);
 }
 if(active<0||in_loop)return;
 const rygar_music_track_t *song=&rygar_music_tracks[active];
 if(!song->loop) {
  if(!suspended.valid){if(frame>=until_check)active=-1;return;}
  if(frame+60<until_check || (frame&7))return;
  cd_block_status_t status;
  if(cd_block_cmd_status_get(&status))return;
  unsigned state=status.cd_status&15;
  if(state==CD_STATUS_PLAY||state==CD_STATUS_SEEK||state==CD_STATUS_BUSY)return;
  if(status.fad+1<track_fad[active+2]+song->sectors)return;
  unsigned index=suspended.index,offset=suspended.offset;suspended.valid=false;
  pause_probe.resumed++;pending=-1;attempts=0;play_from(index,false,offset);
  return;
 }
 if(frame+60<until_check || (frame&7))return;
 cd_block_status_t status;
 int result=cd_block_cmd_status_get(&status);
 if(result){music_probe.return_code=result;return;}
 music_probe.last_status=status.cd_status;music_probe.last_fad=status.fad;
 unsigned state=status.cd_status&15;
 if(state!=CD_STATUS_PLAY&&state!=CD_STATUS_SEEK&&state!=CD_STATUS_BUSY &&
    status.fad>=track_fad[active+2]+song->intro) {
  play(active,true);
 }
}

void rygar_music_pause(unsigned value)
{
 if(value==paused)return;
 if(value) {
  paused_index=active;paused_offset=0;
  if(active>=0) {
   const rygar_music_track_t *song=&rygar_music_tracks[active];
   unsigned offset=started_offset+(frame-started_frame)*75/60;
   if(in_loop)offset=song->intro+(offset-song->intro)%song->loop;
   cd_block_status_t status;
   if(!cd_block_cmd_status_get(&status) && status.fad>=track_fad[active+2] && status.fad<track_fad[active+2]+song->sectors)offset=status.fad-track_fad[active+2];
   if(offset>=song->sectors)offset=song->intro;
   paused_offset=offset;
  }
  SLOT(16,0x16)=0x0f;SLOT(17,0x16)=0x1f;
  if(active>=0)cd_block_cmd_disk_seek(0);
  audio_pause_probe.entered++;audio_pause_probe.index=paused_index;audio_pause_probe.offset=paused_offset;
 } else {
  if(paused_index>=0){pending=-1;attempts=0;play_from(paused_index,false,paused_offset);}
  SLOT(16,0x16)=(7<<5)|0x0f;SLOT(17,0x16)=(7<<5)|0x1f;
  audio_pause_probe.resumed++;
 }
#ifdef RYGAR_EFFECTS
 rygar_effects_pause(value);
#endif
 paused=value;
}
