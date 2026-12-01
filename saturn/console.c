/* Native console flow. The original game consumes the selected DIP values. */
#include "console.h"
#include "console_config.h"
#include "title_timing.h"
#include "settings_codec.h"
#ifdef RYGAR_CD_AUDIO
#include "music.h"
#endif
#if RYGAR_CONSOLE_TEST == 4
#include "playthrough_test.h"
static rygar_playthrough_driver_t playthrough_driver;
static volatile struct {uint32_t magic[2],frames,round_mask,ending_frame,returned_title,ending_seen,score;
#if !defined(RYGAR_DIAGNOSTIC_ROUND) && !defined(RYGAR_NATIVE_LOGIC)
uint8_t ending_ram[0x3000],ending_video[8];
#endif
} campaign_probe={.magic={0x52594743,0x414d504e}};
#if defined(RYGAR_NATIVE_LOGIC) && !defined(RYGAR_DIAGNOSTIC_ROUND)
#include "resources.h"
typedef struct {uint32_t magic[2];uint8_t ram[0x3000],video[8];} ending_snapshot_t;
static volatile ending_snapshot_t *const ending_snapshot=(volatile ending_snapshot_t *)(0x00200000UL+RYGAR_ENDING_OFFSET);
_Static_assert(RYGAR_ENDING_OFFSET+sizeof(ending_snapshot_t)<=RYGAR_AUDIO_WORK_OFFSET,"Ending snapshot overlaps audio arena");
#endif
#endif
static rygar_machine_t title,demo;
static unsigned demo_ready,idle,loading,demo_frames,start_release;
static volatile struct {uint32_t magic[2],entries,exits,frames,demo_flag_seen,exit_starts;} demo_probe={.magic={0x52594744,0x454d4f21}};
static unsigned paused;
static unsigned continue_block;
#if RYGAR_CONSOLE_TEST == 8
static unsigned continue_test_phase,continue_test_wait;
static volatile struct {uint32_t magic[2],frames,seen,counter,held_frames,paused_during,continued,normal_pause,resumed;} continue_probe={.magic={0x52594743,0x4e54494e}};
#endif
static unsigned bezel_enabled=1,bezel_style;
#if RYGAR_CONSOLE_TEST
static volatile struct {uint32_t magic[2],menu,transition,actor,wait,cycles;} timing_probe={.magic={0x52594754,0x49544c45}};
static volatile struct {uint32_t magic[2],lines,accepted,first_text,last_text,playing,start_after_accept;} intro_probe={.magic={0x52594749,0x4e54524f}};
#endif
static volatile struct {uint32_t magic[2],active,blocked,falls,lives;} invincible_probe={.magic={0x52594749,0x4e56494e}};
static volatile struct {uint32_t magic[2],entered,resumed,frames,cycle_change,ram_change;} stop_probe={.magic={0x52594743,0x53544f50}};
static uint64_t stopped_cycles;
static uint32_t stopped_ram;
static uint32_t ram_hash(const rygar_machine_t *m)
{
 typedef uint32_t word_t __attribute__((may_alias));
 const word_t *words=(const word_t *)(const void *)m->ram;
 uint32_t h=2166136261U;
 for(unsigned i=0;i<sizeof(m->ram)/4;i++)h=((h<<1)|(h>>31))^words[i];
 return h;
}
static void palette_refresh(rygar_machine_t *m){for(unsigned i=0;i<1024;i++){m->palette_dirty[i]=1;m->palette_list[i]=i;}m->palette_count=1024;}
#ifdef RYGAR_CD_AUDIO
void rygar_music_pause(unsigned paused);
#endif
static unsigned state,selection,difficulty,lives_index=1,previous,frames,starting,ended,players=1,language;
static volatile struct {
 uint32_t magic[2],frames,state,difficulty,lives,starts,observed_lives,observed_difficulty,start_failed;
} console_probe={.magic={0x52594743,0x4f4e534c}};
static void redraw(rygar_machine_t *m)
{
 for(unsigned i=0;i<2048;i++){m->tile_dirty[i]=1;m->tile_list[i]=i;}
 for(unsigned i=0;i<1024;i++){m->palette_dirty[i]=1;m->palette_list[i]=i;}
 m->tile_count=2048;m->palette_count=1024;m->video_dirty=15;
}
static void redraw_text(rygar_machine_t *m)
{
 m->tile_count=1024;
 for(unsigned i=0;i<1024;i++){m->tile_dirty[i]=1;m->tile_list[i]=i;}
}
static void options(rygar_machine_t *m)
{
 static const uint8_t lives_bits[4]={3,0,1,2};
 m->inputs[7]=(m->inputs[7]&~3)|lives_bits[lives_index];
 m->inputs[9]=(m->inputs[9]&~3)|difficulty;
}
static void sound(unsigned command)
{
#ifdef RYGAR_CD_AUDIO
 rygar_audio_command(command);
#else
 (void)command;
#endif
}
static void title_music(void)
{
 idle=0;sound(0);sound(0x32);
}
unsigned rygar_console_title_duration(void)
{
 /* Keep the original 6 MHz time interval at the port's 100000 cycles/frame. */
 return (RYGAR_ARCADE_TITLE_CYCLES+99999U)/100000U;
}
void rygar_console_init(rygar_machine_t *m)
{
 paused=continue_block=0;m->invincible=0;title=*m;
 if(!demo_ready) {
  uint64_t target=m->cpu.cycles;
  for(unsigned i=0;i<360;i++) {
   target+=100000;
   if(!rygar_run(m,target))break;
   if(memcmp(m->ram+0x1000+7*32+12,title.ram+0x1000+7*32+12,8) || (m->ram[0x1400+7*32+12]&3)!=2) {
    /* Enter the arcade's own title-to-demo transition, not a running stage. */
    demo=*m;demo_ready=1;break;
   }
  }
  *m=title;
 }
 idle=loading=demo_frames=start_release=0;
 state=CONSOLE_TITLE;selection=0;previous=0;starting=ended=0;
 options(m);redraw(m);title_music();
}
void rygar_console_settings_get(rygar_settings_data_t *s){*s=(rygar_settings_data_t){difficulty,lives_index,language,bezel_enabled,bezel_style};}
int rygar_console_settings_set(const rygar_settings_data_t *s){if(!rygar_settings_valid(s))return 0;difficulty=s->difficulty;lives_index=s->lives_index;language=s->language;bezel_enabled=s->bezel_enabled;bezel_style=s->bezel_style;return 1;}
static unsigned continue_prompt(const rygar_machine_t *m)
{
 /* The arcade writes this stable label before drawing the countdown, and
  * removes it only after Continue is accepted or the timer expires. */
 return !memcmp(m->ram+0x114c,"CONTINUE",8);
}
unsigned rygar_console_continue_active(void){return continue_block;}
unsigned rygar_console_state(void){return state;}
unsigned rygar_console_paused(void){return paused;}
unsigned rygar_console_loading(void){return loading;}
unsigned rygar_console_selection(void){return selection;}
unsigned rygar_console_difficulty(void){return difficulty;}
unsigned rygar_console_lives(void){return lives_index+2;}
unsigned rygar_console_language(void){return language;}
unsigned rygar_console_bezel_enabled(void){return bezel_enabled;}
unsigned rygar_console_bezel_style(void){return bezel_style;}
int rygar_console_before(rygar_machine_t *m,unsigned buttons,unsigned port2)
{
 frames++;
#if RYGAR_CONSOLE_TEST == 1
 buttons=0;
 if(frames==300||frames==1050||frames==1500||frames==1530||frames==1560)buttons=CONSOLE_DOWN;
 if(frames==600||frames==1800||frames==2400)buttons=CONSOLE_OK;
 if(frames==900||frames==1200)buttons=CONSOLE_RIGHT;
 if(frames==2100)buttons=CONSOLE_UP;
 /* The full original intro now extends beyond frame3000. Test pauses only
  * after it has completed, so all four edges reach active gameplay. */
 if(frames==3300||frames==3500||frames==3680||frames==3860)buttons=CONSOLE_START;
#elif RYGAR_CONSOLE_TEST == 8
 buttons=0;continue_probe.frames=frames;
 if(frames==60)buttons=CONSOLE_START|CONSOLE_OK;
 if(state==CONSOLE_PLAYING && !continue_test_phase && continue_prompt(m)) {
  unsigned player=m->ram[0x30]|((unsigned)m->ram[0x31]<<8);
  continue_probe.seen=1;continue_probe.counter=m->ram[player-0xc000+2];continue_test_phase=1;continue_test_wait=180;
 }
 if(continue_test_phase==1) {
  if(continue_test_wait)continue_test_wait--;
  else if(continue_probe.held_frames<30){buttons=CONSOLE_START|CONSOLE_OK;continue_probe.held_frames++;}
  else if(!continue_block && !continue_prompt(m)){continue_probe.continued=1;continue_test_phase=2;continue_test_wait=60;}
 }else if(continue_test_phase==2) {
  if(continue_test_wait)continue_test_wait--;
  else {buttons=CONSOLE_START|CONSOLE_OK;continue_test_phase=3;continue_test_wait=90;}
 }else if(continue_test_phase==3) {
  if(paused)continue_probe.normal_pause=1;
  if(continue_test_wait)continue_test_wait--;
  else {buttons=CONSOLE_START|CONSOLE_OK;continue_test_phase=4;}
 }else if(continue_test_phase==4 && !paused)continue_probe.resumed=1;
#elif RYGAR_CONSOLE_TEST == 7
 buttons=0;
 if(frames==60){const rygar_settings_data_t saved={3,3,1,0,2};rygar_console_settings_set(&saved);}
#elif RYGAR_CONSOLE_TEST == 6
 buttons=0;
 if(frames==60||frames==180||frames==240||frames==300)buttons=CONSOLE_DOWN;
 if(frames==120)buttons=CONSOLE_OK;
 if(frames==360||frames==720)buttons=CONSOLE_RIGHT;
 if(frames==960)buttons=CONSOLE_BACK;
 if(frames==1020)buttons=CONSOLE_UP;
 if(frames==1080)buttons=CONSOLE_OK|CONSOLE_START|CONSOLE_L|CONSOLE_R;
 if(frames==1800||frames==2100||frames==2400||frames==2940||frames==3000)buttons=CONSOLE_R;
 if(frames>=2640&&frames<2760)buttons=CONSOLE_L;
 if(frames==2880||frames==3060)buttons=CONSOLE_START;
#elif RYGAR_CONSOLE_TEST == 5
 buttons=0;
 if(frames==10||frames==30||frames==40)buttons=CONSOLE_DOWN;
 if(frames==20)buttons=CONSOLE_OK;
 if(frames==50)buttons=CONSOLE_RIGHT;
 if(frames==60)buttons=CONSOLE_BACK;
 if(frames==70)buttons=CONSOLE_UP;
 if(frames==80)buttons=CONSOLE_OK|CONSOLE_START;
#elif RYGAR_CONSOLE_TEST == 2
 static unsigned exit_hold,after_returns;
 buttons=0;
 if(state==CONSOLE_DEMO && demo_frames>=300 && demo_probe.exits<2)exit_hold=8;
 if(exit_hold){buttons=CONSOLE_START|CONSOLE_OK;exit_hold--;}
 if(state==CONSOLE_TITLE && demo_probe.exits>=2 && !exit_hold && ++after_returns==60)buttons=CONSOLE_START|CONSOLE_OK;
#elif RYGAR_CONSOLE_TEST == 4
 buttons=frames==1?(CONSOLE_OK|CONSOLE_START|CONSOLE_L|CONSOLE_R):0;
 rygar_playthrough_pad(m,frames-1,&playthrough_driver);
#elif RYGAR_CONSOLE_TEST == 3
 buttons=0;
 if(frames==300)buttons=CONSOLE_OK|CONSOLE_START|CONSOLE_L|CONSOLE_R;
 if(frames==1200||frames==1380)buttons=CONSOLE_START;
#endif
 unsigned pressed=buttons&~previous;previous=buttons;options(m);
 if(start_release && !(buttons&CONSOLE_START) && !port2)start_release=0;
 console_probe.frames=frames;console_probe.state=state;
 console_probe.difficulty=difficulty;console_probe.lives=lives_index+2;
 if(state==CONSOLE_DEMO && (pressed&CONSOLE_START)) {
  *m=title;state=CONSOLE_TITLE;selection=0;idle=0;loading=1;
  options(m);redraw(m);title_music();
  demo_probe.exits++;demo_probe.exit_starts=console_probe.starts;
  console_probe.state=state;return 0;
 }
 if(loading) {
  if(m->tile_count||m->palette_count)return 0;
  loading=0;
  if(state==CONSOLE_DEMO) {
   memset(m->inputs,0,5);m->inputs[7]=demo.inputs[7];m->inputs[9]=demo.inputs[9];
   return 2; /* Rebase the caller's virtual deadline after the saved demo entry. */
  }
 }
 if(state==CONSOLE_DEMO) {
  m->inputs[0]=m->inputs[1]=m->inputs[2]=m->inputs[3]=m->inputs[4]=0;
  m->inputs[7]=demo.inputs[7];m->inputs[9]=demo.inputs[9];
  demo_frames++;demo_probe.frames++;return 1;
 }
 if(state<=CONSOLE_OPTIONS) {
  continue_block=0;
  m->inputs[0]=m->inputs[1]=m->inputs[2]=m->inputs[3]=m->inputs[4]=0;
  if(state==CONSOLE_TITLE && !buttons && !port2)idle++;else idle=0;
  if(state==CONSOLE_TITLE && idle>=rygar_console_title_duration() && demo_ready) {
#if RYGAR_CONSOLE_TEST
   if(!timing_probe.cycles){timing_probe.transition=frames;timing_probe.wait=idle;}
   timing_probe.cycles++;
#endif
   title=*m;*m=demo;state=CONSOLE_DEMO;loading=1;demo_frames=0;idle=0;
   redraw(m);sound(0);demo_probe.entries++;console_probe.state=state;
   return 0;
  }
  if(pressed&(CONSOLE_UP|CONSOLE_DOWN)) {
   unsigned count=state==CONSOLE_TITLE?2:5;
   selection=(selection+((pressed&CONSOLE_DOWN)?1:count-1))%count;sound(7);
  }
  if(state==CONSOLE_OPTIONS) {
   if(pressed&(CONSOLE_LEFT|CONSOLE_RIGHT)) {
    unsigned step=(pressed&CONSOLE_RIGHT)?1:3;
    if(selection==0)difficulty=(difficulty+step)&3;
    if(selection==1)lives_index=(lives_index+step)&3;
    if(selection==2)language^=1;
    if(selection==3)bezel_enabled^=1;
    options(m);sound(7);
   }
   if(selection==3 && (pressed&CONSOLE_OK) && !(pressed&(CONSOLE_LEFT|CONSOLE_RIGHT))){bezel_enabled^=1;sound(7);}
   if((pressed&CONSOLE_BACK)||((pressed&CONSOLE_OK)&&selection==4)){state=CONSOLE_TITLE;selection=1;title_music();}
  } else if(pressed&CONSOLE_OK) {
   unsigned cheat=(pressed&CONSOLE_START) && (buttons&CONSOLE_L) && (buttons&CONSOLE_R);
   if(selection==1 && !cheat){state=CONSOLE_OPTIONS;selection=0;}
   else {
    m->invincible=cheat?1:0;m->safe_valid=0;m->blocked_damage=m->rescued_falls=0;
    players=cheat?1:(port2?2:1);
    start_release=1;state=CONSOLE_STARTING;starting=0;m->ram[0x3a]=players;
    sound(0);redraw_text(m);
   }
  }
  console_probe.state=state;
  return 0;
 }
 if(state==CONSOLE_STARTING) {
  m->inputs[0]=m->inputs[1]=m->inputs[2]=m->inputs[3]=0;
  starting++;m->inputs[4]=(m->ram[0x3a]<players)?0:((starting%24)<8?(players==2?1:2):0);
#if RYGAR_CONSOLE_TEST
  if(m->ram[0x3a]<players){if(!intro_probe.accepted)intro_probe.accepted=frames;intro_probe.start_after_accept|=m->inputs[4];}
#endif
  if(starting>1800){console_probe.start_failed++;*m=title;state=CONSOLE_TITLE;selection=0;options(m);redraw(m);title_music();return 0;}
 } else {
  if(start_release){m->inputs[4]=0;pressed&=~CONSOLE_START;if(!(buttons&CONSOLE_START)&&!port2)start_release=0;}
  /* Shoulder edges change only the presentation. Keep the title's L+R+Start
   * shortcut and simultaneous shoulder presses distinct from cycling. */
  if(bezel_enabled && !(pressed&CONSOLE_START) && (buttons&(CONSOLE_L|CONSOLE_R))!=(CONSOLE_L|CONSOLE_R)) {
   unsigned edge=pressed&(CONSOLE_L|CONSOLE_R);
   if(edge==CONSOLE_L)bezel_style=(bezel_style+2)%3;
   if(edge==CONSOLE_R)bezel_style=(bezel_style+1)%3;
  }
  unsigned player=m->ram[0x30]|((unsigned)m->ram[0x31]<<8);
  unsigned active=(m->ram[0x29]&3) && player>=0xc000 && player+2<0xd000 && m->ram[player-0xc000+2]!=0;
  unsigned actor=m->ram[0x32]|((unsigned)m->ram[0x33]<<8);
  unsigned actor_ready=actor>=0xc000 && actor<0xd000 && (m->ram[actor-0xc000]&1);
  if(continue_prompt(m))continue_block=1;
  /* Lives can be restored before the displayed prompt is erased. Keep Start
   * reserved for Continue until cleanup, player readiness and button release. */
  else if(continue_block && active && actor_ready && !(buttons&CONSOLE_START) && !port2)continue_block=0;
  if((pressed&CONSOLE_START) && ((!continue_block&&active)||paused)) {
   paused=!paused;palette_refresh(m);
#ifdef RYGAR_CD_AUDIO
   rygar_music_pause(paused);
#endif
   if(paused){stop_probe.entered++;stopped_cycles=m->cpu.cycles;stopped_ram=ram_hash(m);}
   else {stop_probe.resumed++;stop_probe.cycle_change|=m->cpu.cycles!=stopped_cycles;stop_probe.ram_change|=ram_hash(m)!=stopped_ram;}
   m->inputs[4]=0;
  }
#if RYGAR_CONSOLE_TEST == 8
  if(continue_test_phase==1 && paused)continue_probe.paused_during++;
#endif
  if(paused){stop_probe.frames++;return 0;}
  /* Credits are internal to the arcade engine; Start can continue directly. */
  m->inputs[4]&=3;
  if((m->inputs[4]&3)&&!m->ram[0x3a])m->ram[0x3a]=1;
#if RYGAR_CONSOLE_TEST == 1 || RYGAR_CONSOLE_TEST == 2
  m->inputs[0]=2;m->inputs[1]=(frames%12<8?1:0)|(frames%75<5?2:0);
#endif
 }
 return 1;
}
void rygar_console_after(rygar_machine_t *m)
{
 if(state==CONSOLE_PLAYING && continue_prompt(m))continue_block=1;
#if RYGAR_CONSOLE_TEST == 4
 campaign_probe.frames=frames;
 if(state==CONSOLE_PLAYING && m->ram[0x104]<27)campaign_probe.round_mask|=1U<<m->ram[0x104];
 /* THE END uses the original two-row large font, verified by host capture. */
 static const uint8_t ending_tiles[]={0x14,0x15,0x18,0x19,0x1c,0x1d,0x3f,0x3f,0x1c,0x1d,0x20,0x21,0x24,0x25};
 if(!campaign_probe.ending_seen && m->ram[0x104]==26 && !memcmp(m->ram+0x1000+14*32+9,ending_tiles,sizeof ending_tiles)) {
  campaign_probe.ending_seen=1;campaign_probe.ending_frame=frames;
#ifndef RYGAR_DIAGNOSTIC_ROUND
#ifdef RYGAR_NATIVE_LOGIC
  memcpy((void *)ending_snapshot->ram,m->ram,sizeof m->ram);
  memcpy((void *)ending_snapshot->video,m->video,sizeof m->video);
  ending_snapshot->magic[0]=0x52594745;ending_snapshot->magic[1]=0x4e445221;
#else
  memcpy((void *)campaign_probe.ending_ram,m->ram,sizeof m->ram);
  memcpy((void *)campaign_probe.ending_video,m->video,sizeof m->video);
#endif
#endif
 }
 if(state==CONSOLE_TITLE && campaign_probe.round_mask==0x07ffffff)campaign_probe.returned_title=1;
#endif
#if RYGAR_CONSOLE_TEST
 if(state==CONSOLE_STARTING) {
  unsigned at=0x10500;
  for(unsigned row=0;row<8;row++) {
   unsigned begin=at;while(m->bank_data[at-0x10000]!=255)at++;
   if(!memcmp(m->ram+0x1000+7*32+2+row*64,m->bank_data+begin-0x10000,at-begin)) {
    intro_probe.lines|=1U<<row;if(!intro_probe.first_text)intro_probe.first_text=frames;intro_probe.last_text=frames;
   }
   at++;
  }
 }
#endif
 invincible_probe.active=m->invincible;invincible_probe.blocked=m->blocked_damage;
 invincible_probe.falls=m->rescued_falls;invincible_probe.lives=m->ram[0xa0];
 if(paused)return;
 if(state==CONSOLE_PLAYING && m->invincible) {
  unsigned p=m->ram[0x32]|((unsigned)m->ram[0x33]<<8);
  if(p>=0xc000 && p+0x48<=0xd000) {
   const uint8_t *a=m->ram+p-0xc000;
   if((a[0]&1) && !(a[1]&1) && a[7]<0xc0) {
    m->safe_valid=1;m->safe_y=a[7];m->safe_x=a[8];
    m->safe_scroll=m->video[0]|((unsigned)m->video[1]<<8);
   }
  }
 }
 if(state==CONSOLE_DEMO) {
#if RYGAR_CONSOLE_TEST
  if(!timing_probe.actor && (m->ram[0x2e]&0x20) && (m->ram[0xce]&1))timing_probe.actor=frames;
#endif
  if(m->ram[0x2e]&0x20)demo_probe.demo_flag_seen=1;
  if(demo_frames>120 && !memcmp(m->ram+0x1000+7*32+12,title.ram+0x1000+7*32+12,8) && (m->ram[0x1400+7*32+12]&3)==2) {
   *m=title;state=CONSOLE_TITLE;selection=0;idle=0;loading=1;options(m);redraw(m);title_music();
  }
  console_probe.state=state;return;
 }
 if(state==CONSOLE_STARTING && (m->ram[0x29]&3) && (m->ram[0xce]&1)) {
  state=CONSOLE_PLAYING;console_probe.starts++;
#if RYGAR_CONSOLE_TEST
  intro_probe.playing=frames;
#endif
  console_probe.observed_lives=m->ram[0xa0];
  console_probe.observed_difficulty=m->inputs[9]&3;
 }
 if(state==CONSOLE_PLAYING) {
  if(m->ram[0x29]&3)ended=0;else if(++ended>=300 &&
    !memcmp(m->ram+0x1000+7*32+12,title.ram+0x1000+7*32+12,8) &&
    (m->ram[0x1400+7*32+12]&3)==2) {
   /* Let the arcade finish game-over/high-score handling before freezing its
    * title. Preserve its live RAM, including scores, instead of restoring it. */
   m->invincible=0;state=CONSOLE_TITLE;selection=0;ended=0;idle=0;m->ram[0x3a]=0;
   options(m);redraw_text(m);title_music();
  }
 }
 console_probe.state=state;
}
