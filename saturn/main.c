/* Rygar Saturn prototype: VDP2 tilemaps + VDP1 sprites.
 * Default: validated static scenes. RYGAR_NATIVE_LOGIC: translated Z80 on SH-2.
 * 320x224 output: arcade 256x224 centered with 32-pixel side borders.
 */
#include <yaul.h>
#include <string.h>
#ifdef RYGAR_CD_AUDIO
#include "music.h"
#ifdef RYGAR_EFFECTS
#include "effects.h"
#endif
#endif
#ifdef RYGAR_NATIVE_LOGIC
#include "engine/z80.h"
#include "resources.h"
#include "render_config.h"
#ifdef RYGAR_TEST_INPUTS
#include "test_input_config.h"
#endif
#ifdef RYGAR_CONSOLE_UI
#include "console.h"
#include "console_config.h"
#include "text.h"
#include "pause_art.h"
#include "bezel.h"
#include "settings.h"
static bool console_scan;
#if RYGAR_CONSOLE_TEST
volatile uint32_t command_probe[4]={0x52594743,0x4d444d58,0,0};
#endif
#if RYGAR_CONSOLE_TEST == 5
volatile uint32_t text_probe[5]={0x52594754,0x45585421,0,0,0};
#endif
#endif
static rygar_machine_t machine;
static uint8_t program_data[0x10000] __aligned(4);
static smpc_peripheral_digital_t digital[2];
static void controls_update(void)
{
    smpc_peripheral_process();
    machine.inputs[4]=0;
    for(unsigned player=0;player<2;player++) {
        smpc_peripheral_digital_t *pad=&digital[player];
        smpc_peripheral_digital_port(player+1,pad);
        machine.inputs[player*2]=0;
        machine.inputs[player*2+1]=0;
        if(!pad->connected)continue;
        /* libyaul pressed is the complete current state; held is a new edge.
         * Rygar itself detects coin/start edges, so preserve sustained presses. */
        machine.inputs[player*2]=
            (pad->pressed.button.left?(player?2:1):0)|
            (pad->pressed.button.right?(player?1:2):0)|
            (pad->pressed.button.down?4:0)|(pad->pressed.button.up?8:0);
        machine.inputs[player*2+1]=(pad->pressed.button.a?1:0)|
            ((pad->pressed.button.b||pad->pressed.button.c)?2:0);
        machine.inputs[4]|=(pad->pressed.button.start?(player?1:2):0)|
            (pad->pressed.button.x?(player?4:8):0);
    }
}
static volatile struct {
    uint32_t magic[2],active,frames,vblanks,logic_ticks,draw_ticks,max_logic,max_draw;
    uint32_t wait_ticks,max_wait,phase_vblanks,phase_frames,phase_logic,phase_draw,phase_wait,phase_marked;
} performance_probe={.magic={0x52594741,0x52505246}};
static volatile struct {
    uint32_t magic[2],frames,maps,sprites,upload,cells;
    uint32_t phase_frames,phase_maps,phase_sprites,phase_upload,phase_cells;
} draw_probe={.magic={0x52594741,0x5244544c}};
/* Full-frame CPU occupancy, including inputs, IRQs and VDP1 waits.
 * The audio arena is reserved, not yet used by an audio implementation. */
static volatile struct {
    uint32_t magic[2],frames,work_ticks,max_work,max_frame,max_pc;
    uint32_t period_ticks,min_period,max_period,previous_frt;
    uint32_t audio_work_offset,audio_work_bytes,sound_ram_bytes;
} budget_probe={.magic={0x52594742,0x55444754},.min_period=0xffffffffU,
    .audio_work_offset=RYGAR_AUDIO_WORK_OFFSET,.audio_work_bytes=RYGAR_AUDIO_WORK_BYTES,
    .sound_ram_bytes=RYGAR_SOUND_RAM_BYTES};
static void profile_vblank(void *work)
{
    (void)work;
    if(performance_probe.active) {
        const uint16_t now=cpu_frt_count_get();
        if(performance_probe.vblanks) {
            const uint16_t period=(uint16_t)(now-budget_probe.previous_frt);
            budget_probe.period_ticks=period;
            if(period<budget_probe.min_period)budget_probe.min_period=period;
            if(period>budget_probe.max_period)budget_probe.max_period=period;
        }
        budget_probe.previous_frt=now;performance_probe.vblanks++;
    }
}
/* Checkpoints are independent of original RAM and do not drive game logic. */
typedef struct {
    uint32_t magic[2],complete,current_cycles,error,missing;
    uint16_t state[19];uint8_t ram[0x3000];
} checkpoint_t;
_Static_assert(RYGAR_CHECKPOINT_45_OFFSET+sizeof(checkpoint_t)<=RYGAR_CHECKPOINT_21_OFFSET,"Checkpoint overlap");
_Static_assert(RYGAR_AUDIO_WORK_OFFSET+RYGAR_AUDIO_WORK_BYTES<=RYGAR_CHECKPOINT_45_OFFSET,"Checkpoint overlaps audio arena");
_Static_assert(RYGAR_CHECKPOINT_21_OFFSET+sizeof(checkpoint_t)<=RYGAR_COLD_CODE_OFFSET,"Checkpoint overlaps native code");
static volatile checkpoint_t *const native_probe=(volatile checkpoint_t *)LWRAM(RYGAR_CHECKPOINT_21_OFFSET);
static volatile checkpoint_t *const long_probe=(volatile checkpoint_t *)LWRAM(RYGAR_CHECKPOINT_45_OFFSET);
typedef struct {
    uint32_t magic[2],count,overflow;
    struct {uint32_t frame,logic,draw,wait,vblanks,pc;} rows[64];
} drop_probe_t;
static volatile drop_probe_t drop_probe={.magic={0x52594744,0x524f5053}};
static volatile drop_probe_t startup_drop_probe={.magic={0x52594753,0x54415254}};
static void checkpoint_capture(volatile checkpoint_t *p,uint64_t target)
{
    z80_t *z=&machine.cpu;
    p->current_cycles=(uint32_t)z->cycles;p->error=z->error;p->missing=z->missing_key;
    if(!p->complete && z->cycles>=target) {
        const uint16_t state[]={get_af(z),get_bc(z),get_de(z),get_hl(z),z->ix,z->iy,z->sp,
            z->af2,z->bc2,z->de2,z->hl2,z->i,z->r,z->im,z->iff1,z->iff2,z->wz,machine.bank,z->pc};
        for(unsigned i=0;i<19;i++)p->state[i]=state[i];
        /* Both byte arrays are even-aligned. Halfword copies preserve the
         * snapshot format while halving the number of slow LWRAM writes. */
        typedef uint16_t snapshot_half_t __attribute__((may_alias));
        _Static_assert(__builtin_offsetof(checkpoint_t,ram)%2==0,"Snapshot alignment");
        _Static_assert(__builtin_offsetof(rygar_machine_t,ram)%2==0,"Source alignment");
        volatile snapshot_half_t *dst=(volatile snapshot_half_t *)(void *)p->ram;
        const snapshot_half_t *src=(const snapshot_half_t *)(const void *)machine.ram;
        for(unsigned i=0;i<sizeof(machine.ram)/2;i++)dst[i]=src[i];
        p->complete=1;
    }
}
static void checkpoint_update(void)
{
#ifdef RYGAR_TEST_INPUTS
    checkpoint_capture(native_probe,RYGAR_TEST_END_CYCLES);
#else
    checkpoint_capture(native_probe,126000000);
#endif
    checkpoint_capture(long_probe,270000000);
}
#endif

#define CMD_COUNT 1024
#define SCENE_SIZE 0x3008
#define SCENE_COUNT 5
#define BACK VDP2_VRAM_ADDR(3, 0x1fffe)
#define MAP(n) VDP2_VRAM_ADDR(3, (n)*0x4000)
static vdp2_vram_t text_map=MAP(2);
#if defined(RYGAR_NATIVE_LOGIC) && RYGAR_SPLIT_COMMANDS
/* Normal lists remain DMA-readable in HWRAM. Rare overflow uses the unused
 * fixed-ROM staging gap, retaining the original 1024-command capacity. */
#define FAST_COMMANDS 512U
static vdp1_cmdt_t fast_commands[FAST_COMMANDS];
static inline vdp1_cmdt_t *command_get(unsigned index)
{
    return index<FAST_COMMANDS?fast_commands+index:(vdp1_cmdt_t *)LWRAM(RYGAR_COMMANDS_OFFSET)+(index-FAST_COMMANDS);
}
_Static_assert(RYGAR_COMMANDS_OFFSET+(CMD_COUNT-FAST_COMMANDS)*sizeof(vdp1_cmdt_t)<=0x10000,"Command overflow overlaps bank ROM staging");
static void commands_put(unsigned count)
{
#if defined(RYGAR_CONSOLE_UI) && RYGAR_CONSOLE_TEST
    extern volatile uint32_t command_probe[4];
    if(count>command_probe[2])command_probe[2]=count;
    if(count>FAST_COMMANDS)command_probe[3]++;
#endif
    if(count<=FAST_COMMANDS && RYGAR_SPLIT_COMMANDS==1){vdp1_sync_cmdt_put(fast_commands,count,0);return;}
    vdp1_sync_wait();
    unsigned first=count<FAST_COMMANDS?count:FAST_COMMANDS;
    memcpy((void *)VDP1_VRAM(0),fast_commands,first*sizeof(vdp1_cmdt_t));
    if(count>first)memcpy((void *)VDP1_VRAM(first*sizeof(vdp1_cmdt_t)),command_get(first),(count-first)*sizeof(vdp1_cmdt_t));
    vdp1_sync_force_put();
}
#else
static vdp1_cmdt_t commands[CMD_COUNT];
static inline vdp1_cmdt_t *command_get(unsigned index){return commands+index;}
static void commands_put(unsigned count){vdp1_sync_cmdt_put(commands,count,0);}
#endif
static vdp1_vram_partitions_t partitions;
#ifndef RYGAR_NATIVE_LOGIC
static unsigned char scenes[SCENE_COUNT*SCENE_SIZE] __aligned(4);
#endif
static cdfs_filelist_t filelist;
static const vdp2_scrn_t layers[3] = {VDP2_SCRN_NBG0, VDP2_SCRN_NBG1, VDP2_SCRN_NBG2};

static void fatal(void)
{
#ifdef RYGAR_NATIVE_LOGIC
    performance_probe.active=0;
    if(!machine.cpu.error)machine.cpu.error=5;
    checkpoint_update();
#endif
    vdp2_scrn_display_set(VDP2_SCRN_DISP_NONE);
    vdp2_scrn_back_color_set(BACK, RGB1555(1,31,0,31));
    for (;;) { vdp2_sync(); vdp2_sync_wait(); }
}
static void load(const char *name, void *dst, unsigned expected)
{
    for (unsigned i=0; i<filelist.entries_count; i++) {
        const cdfs_filelist_entry_t *e=&filelist.entries[i];
        if (e->type == CDFS_ENTRY_TYPE_FILE && strncmp(e->name,name,strlen(name))==0) {
            if (e->size != expected || cd_block_sectors_read(e->starting_fad,dst,e->size)!=0) fatal();
            return;
        }
    }
    fatal();
}
#ifdef RYGAR_CONSOLE_UI
static void loading_show(void *buffer)
{
    /* Boot-only scratch, between original cell/PAUSE and grouped textures.
     * No permanent CPU RAM allocation or gameplay rendering work. */
    const uintptr_t texture=VDP1_VRAM(0x2c000);
    if((uintptr_t)partitions.remaining_base>texture ||
       texture+320*224>VDP1_VRAM(0x40000))fatal();
    vdp2_scrn_display_set(VDP2_SCRN_DISP_NONE);
    vdp2_cram_mode_set(1);
    load("LOAD.PAL",buffer,256*2);
    memcpy((void *)VDP2_CRAM_MODE_1_OFFSET(0,0,0)+1280*2,buffer,256*2);
    load("LOAD.TEX",buffer,320*224);
    memcpy((void *)texture,buffer,320*224);
    vdp2_sprite_priority_set(0,7);
    for(unsigned i=0;i<4;i++)memset(command_get(i),0,sizeof(vdp1_cmdt_t));
    vdp1_cmdt_system_clip_coord_set(command_get(0));
    vdp1_cmdt_vtx_system_clip_coord_set(command_get(0),(int16_vec2_t)INT16_VEC2_INITIALIZER(319,223));
    vdp1_cmdt_local_coord_set(command_get(1));
    vdp1_cmdt_vtx_local_coord_set(command_get(1),(int16_vec2_t)INT16_VEC2_INITIALIZER(0,0));
    command_get(2)->cmd_pmod=0x00e0; /* 256 colours, opaque, no end-code pixels. */
    command_get(2)->cmd_colr=1280;
    vdp1_cmdt_char_base_set(command_get(2),texture);
    vdp1_cmdt_char_size_set(command_get(2),320,224);
    vdp1_cmdt_end_set(command_get(3));
    commands_put(4);vdp1_sync_render();vdp1_sync();
    vdp2_sync();vdp2_sync_wait();
}
#endif
static rgb1555_t color(unsigned hi, unsigned lo)
{
    unsigned r=lo>>4, g=lo&15, b=hi&15;
#ifdef RYGAR_CONSOLE_UI
    if(rygar_console_paused()){r>>=1;g>>=1;b>>=1;}
#endif
    return RGB1555(1,(r*17)>>3,(g*17)>>3,(b*17)>>3);
}
static void game_display_set(uint16_t screens)
{
#ifdef RYGAR_CONSOLE_UI
    if(rygar_bezel_visible())screens|=VDP2_SCRN_DISPTP_NBG3;
#endif
    vdp2_scrn_display_set(screens);
}
static void video_init(void)
{
#ifdef RYGAR_CONSOLE_UI
    /* 2048 colours: PAUSE has its own palette outside the arcade 0..1023. */
    vdp2_cram_mode_set(1);
#endif
    vdp2_vram_cycp_t cycp;
    for (int b=0;b<4;b++) {
        cycp.pt[b].t0 = b==3 ? VDP2_VRAM_CYCP_PNDR_NBG0 : VDP2_VRAM_CYCP_CHPNDR_NBG0;
        cycp.pt[b].t1 = b==3 ? VDP2_VRAM_CYCP_PNDR_NBG1 : VDP2_VRAM_CYCP_CHPNDR_NBG1;
        cycp.pt[b].t2 = b==3 ? VDP2_VRAM_CYCP_PNDR_NBG2 : VDP2_VRAM_CYCP_CHPNDR_NBG2;
        cycp.pt[b].t3=VDP2_VRAM_CYCP_NO_ACCESS;
#ifdef RYGAR_CONSOLE_UI
        cycp.pt[b].t3=b==3?VDP2_VRAM_CYCP_PNDR_NBG3:b==2?VDP2_VRAM_CYCP_CHPNDR_NBG3:VDP2_VRAM_CYCP_NO_ACCESS;
#endif
        cycp.pt[b].t4=cycp.pt[b].t5=cycp.pt[b].t6=cycp.pt[b].t7=VDP2_VRAM_CYCP_NO_ACCESS;
#ifdef RYGAR_CONSOLE_UI
        if(b==2)cycp.pt[b].t7=VDP2_VRAM_CYCP_CHPNDR_NBG3; /* PND at T3 permits CP at T0..T3 or T7, not T4. */
#endif
    }
    vdp2_vram_cycp_set(&cycp);
    for (int i=0;i<3;i++) {
        const vdp2_vram_t m=MAP(i);
        const vdp2_scrn_normal_map_t map={.plane_a=m,.plane_b=m,.plane_c=m,.plane_d=m};
        const vdp2_scrn_cell_format_t format={
            .scroll_screen=layers[i], .ccc=VDP2_SCRN_CCC_PALETTE_16,
            .char_size=VDP2_SCRN_CHAR_SIZE_1X1, .pnd_size=2,
            .aux_mode=VDP2_SCRN_AUX_MODE_0, .plane_size=VDP2_SCRN_PLANE_SIZE_1X1,
            .cpd_base=VDP2_VRAM_ADDR(0,0), .palette_base=VDP2_CRAM_MODE_1_OFFSET(0,0,0)};
        vdp2_scrn_cell_format_set(&format,&map);
        vdp2_scrn_priority_set(layers[i],i==0?4:i==1?2:6);
    }
    /* Entry 1024 is outside the arcade palette (0..1023). Opaque VDP1
     * side masks use it so the arcade backdrop can retain its own colour. */
    ((volatile uint16_t *)VDP2_CRAM_MODE_1_OFFSET(0,0,0))[1024]=RGB1555(1,0,0,0).raw;
#ifdef RYGAR_CONSOLE_UI
    for(unsigned i=0;i<16;i++)((volatile uint16_t *)VDP2_CRAM_MODE_1_OFFSET(0,0,0))[1040+i]=pause_palette[i];
#endif
    /* Sprite type 0 selects four priority registers through bits 14-15. */
    vdp2_sprite_priority_set(0,7);
    vdp2_sprite_priority_set(1,5);
    vdp2_sprite_priority_set(2,3);
    vdp2_sprite_priority_set(3,1);
    vdp2_ioregs_t *regs=vdp2_regs_get();
    regs->wpsx0=32*2; regs->wpex0=287*2;
    regs->wpsy0=0; regs->wpey0=223;
    regs->wctla=0x0303; regs->wctlb=0x0003;
    game_display_set(VDP2_SCRN_DISPTP_NBG0|VDP2_SCRN_DISPTP_NBG1|VDP2_SCRN_DISPTP_NBG2);
}
static inline void map_tile_set(unsigned layer,unsigned entry,unsigned code,unsigned attr)
{
    volatile uint32_t *map=(volatile uint32_t *)(layer==2?text_map:MAP(layer));
    const unsigned palette=(layer==0?32:layer==1?48:16)+(attr>>4);
    const uint32_t pnd=palette<<16;
    if(layer==2) {
        const unsigned x=entry%32,y=entry/32;
        const uint32_t value=pnd|(8192+code);
        map[y*64+x]=map[y*64+x+32]=value;
        map[(y+32)*64+x]=map[(y+32)*64+x+32]=value;
    } else {
        const unsigned x=(entry%32)*2,y=(entry/32)*2;
        const unsigned first=(layer==1?4096:0)+code*4;
        for(unsigned row=0;row<2;row++)for(unsigned col=0;col<2;col++) {
            const uint32_t value=pnd|(first+row*2+col);
            map[(y+row)*64+x+col]=value;map[(y+row+32)*64+x+col]=value;
        }
    }
}
static void scroll_update(const unsigned char *regs)
{
    for(unsigned layer=0;layer<3;layer++) {
        int sx=-32,sy=16;
        if(layer<2){const unsigned char *p=regs+(layer==0?0:3);sx+=48+p[0]+256*p[1];sy+=p[2];}
        vdp2_scrn_scroll_x_set(layers[layer],(fix16_t)((sx&511)<<16));
        vdp2_scrn_scroll_y_set(layers[layer],(fix16_t)((sy&511)<<16));
    }
}
#ifdef RYGAR_NATIVE_LOGIC
static void native_maps_update(void)
{
    const unsigned char *ram=machine.ram;
    volatile uint16_t *cram=(volatile uint16_t *)VDP2_CRAM_MODE_1_OFFSET(0,0,0);
    unsigned palettes=machine.palette_count,tiles=machine.tile_count;
#ifdef RYGAR_CONSOLE_UI
    uint32_t text_rows=0;static uint32_t translated_rows;
#endif
#ifdef RYGAR_CONSOLE_UI
    if(rygar_console_loading()){if(palettes>256)palettes=256;if(tiles>512)tiles=512;}
#endif
    for(unsigned i=0;i<palettes;i++) {
        const unsigned id=machine.palette_list[i];
        cram[id]=color(ram[0x2800+id*2],ram[0x2801+id*2]).raw;
    }
    vdp2_scrn_back_color_set(BACK,color(ram[0x2a00],ram[0x2a01]));
    for(unsigned i=0;i<tiles;i++) {
        unsigned id=machine.tile_list[i],entry,layer,start,count;
        if(id<1024){layer=2;entry=id;start=0x1000;count=1024;
#ifdef RYGAR_CONSOLE_UI
            if(rygar_console_language()||translated_rows)text_rows|=1U<<(id/32);
#endif
        }
        else if(id<1536){layer=0;entry=id-1024;start=0x1800;count=512;}
        else {layer=1;entry=id-1536;start=0x1c00;count=512;}
        const unsigned attr=ram[start+count+entry];
        const unsigned code=ram[start+entry]+((attr&(layer==2?3:7))<<8);
#ifdef RYGAR_CONSOLE_UI
        if(layer==2 && !(attr&3) && (code=='I'||code=='1'||code=='C'||code=='O'||code=='P'))console_scan=true;
#endif
        map_tile_set(layer,entry,code,attr);
    }
#ifdef RYGAR_CONSOLE_UI
    if(text_rows && rygar_console_state()>CONSOLE_OPTIONS) {
        uint16_t codes[32];uint8_t attrs[32];
        for(unsigned row=0;row<32;row++)if(text_rows&(1U<<row)) {
            unsigned phrase=rygar_console_language()?rygar_text_row(ram,row,codes,attrs):0;
            if(phrase)translated_rows|=1U<<row;
            else if(translated_rows&(1U<<row)) {
                translated_rows&=~(1U<<row);
                for(unsigned x=0;x<32;x++){attrs[x]=ram[0x1400+row*32+x];codes[x]=ram[0x1000+row*32+x]+((attrs[x]&3)<<8);}
            } else continue;
            for(unsigned x=0;x<32;x++)map_tile_set(2,row*32+x,codes[x],attrs[x]);
#if RYGAR_CONSOLE_TEST == 5
            extern volatile uint32_t text_probe[5];
            text_probe[2]=rygar_console_language();if(phrase)text_probe[3]|=1U<<(phrase-1);text_probe[4]++;
#endif
        }
    }
#endif
    for(unsigned i=0;i<tiles;i++)machine.tile_dirty[machine.tile_list[i]]=0;
    for(unsigned i=0;i<palettes;i++)machine.palette_dirty[machine.palette_list[i]]=0;
    machine.tile_count-=tiles;machine.palette_count-=palettes;
    memmove(machine.tile_list,machine.tile_list+tiles,machine.tile_count*sizeof(*machine.tile_list));
    memmove(machine.palette_list,machine.palette_list+palettes,machine.palette_count*sizeof(*machine.palette_list));
    machine.video_dirty=0;scroll_update(machine.video);
}
#else
static void maps_update(const unsigned char *ram, const unsigned char *regs,unsigned dirty)
{
    static unsigned char old_tiles[0x1000];
    static uint16_t old_palette[1024];
    static bool valid;
    volatile uint16_t *cram=(volatile uint16_t *)VDP2_CRAM_MODE_1_OFFSET(0,0,0);
    if(!valid)dirty=15;
    if(dirty&8)for(unsigned i=0;i<1024;i++) {
        const uint16_t raw=((uint16_t)ram[0x2800+i*2]<<8)|ram[0x2801+i*2];
        if(!valid || raw!=old_palette[i]) {
            cram[i]=color(raw>>8,raw&255).raw;old_palette[i]=raw;
        }
    }
    vdp2_scrn_back_color_set(BACK,color(ram[0x2a00],ram[0x2a01]));
    for(int layer=0;layer<3;layer++) {
        const unsigned start=layer==0?0x1800:layer==1?0x1c00:0x1000;
        const unsigned count=layer==2?1024:512;
        if(dirty&(layer==0?1:layer==1?2:4))for(unsigned entry=0;entry<count;entry++) {
            const unsigned char lo=ram[start+entry],attr=ram[start+count+entry];
            const unsigned cache=start-0x1000+entry;
            if(valid && old_tiles[cache]==lo && old_tiles[cache+count]==attr)continue;
            old_tiles[cache]=lo;old_tiles[cache+count]=attr;
            const unsigned code=lo+((attr&(layer==2?3:7))<<8);
            map_tile_set(layer,entry,code,attr);
        }
    }
    scroll_update(regs);
    valid=true;
}
#endif
#ifdef RYGAR_CONSOLE_UI
static void console_text(unsigned row,unsigned column,const char *text,unsigned attr)
{
 for(;*text&&column<32;text++,column++)map_tile_set(2,row*32+column,(uint8_t)*text,attr);
}
static struct {unsigned entry,count,word;} console_masks[32];
static unsigned console_mask_count;
static const char *console_removed[]={"INSERT COIN","1COIN 1PLAY","CREDIT","ONLY 1PLAYER BUTTON","1 OR 2 PLAYER BUTTON","PUSH"};
static void console_text_map_publish(void)
{
 const vdp2_scrn_cell_format_t format={
  .scroll_screen=VDP2_SCRN_NBG2,.ccc=VDP2_SCRN_CCC_PALETTE_16,
  .char_size=VDP2_SCRN_CHAR_SIZE_1X1,.pnd_size=2,
  .aux_mode=VDP2_SCRN_AUX_MODE_0,.plane_size=VDP2_SCRN_PLANE_SIZE_1X1,
  .cpd_base=VDP2_VRAM_ADDR(0,0),.palette_base=VDP2_CRAM_MODE_1_OFFSET(0,0,0)};
 /* These are shadow registers, transferred by vdp2_sync at VBlank. */
 for(unsigned plane=0;plane<4;plane++)vdp2_scrn_map_plane_set(&format,plane,text_map);
}
static void console_draw(void)
{
 unsigned state=rygar_console_state();
 static unsigned last_key=0xffffffff;
 if(rygar_console_loading()){last_key=0xffffffff;game_display_set(VDP2_SCRN_DISP_NONE);return;}
 unsigned key=state|(rygar_console_selection()<<4)|(rygar_console_lives()<<8)|(rygar_console_difficulty()<<12)|(rygar_console_language()<<16)|(rygar_console_bezel_enabled()<<20)|(rygar_settings_status()<<24);
 if(state<=CONSOLE_OPTIONS && last_key==key)return;
 last_key=key;
 if(state<=CONSOLE_OPTIONS) {
  /* Never restore/clear the map being scanned out. The spare 16 KiB plane
   * is in unused B1 VRAM and costs no CPU RAM or gameplay work. */
  text_map=text_map==MAP(2)?MAP(3):MAP(2);
  console_mask_count=0;console_scan=false;
  unsigned selected=rygar_console_selection();
  for(unsigned i=0;i<1024;i++) {
   unsigned attr=machine.ram[0x1400+i];map_tile_set(2,i,machine.ram[0x1000+i]+((attr&3)<<8),attr);
  }
  if(state==CONSOLE_TITLE) {
   game_display_set(VDP2_SCRN_DISPTP_NBG0|VDP2_SCRN_DISPTP_NBG1|VDP2_SCRN_DISPTP_NBG2);
   for(unsigned row=17;row<22;row++)for(unsigned x=0;x<32;x++)map_tile_set(2,row*32+x,32,0);
   console_text(17,12,selected==0?"> START":"  START",selected==0?0xb0:0);
   console_text(20,12,selected==1?"> OPTIONS":"  OPTIONS",selected==1?0xb0:0);
   for(unsigned row=28;row<30;row++)for(unsigned x=0;x<10;x++)map_tile_set(2,row*32+x,1,0x40);
   for(unsigned life=0;life<rygar_console_lives();life++)for(unsigned y=0;y<2;y++)for(unsigned x=0;x<2;x++)
    map_tile_set(2,(28+y)*32+life*2+x,0xc0+y*2+x,0x40);
  } else {
   game_display_set(VDP2_SCRN_DISPTP_NBG2);
   for(unsigned row=0;row<32;row++)if(row<6||row>=16)
    for(unsigned x=0;x<32;x++)map_tile_set(2,row*32+x,32,0);
   static const char *names[4]={"NORMAL","HARD","HARDER","HARDEST"};
   console_text(17,12,"OPTIONS",0xb0);
   console_text(19,2,selected==0?"> DIFFICULTY":"  DIFFICULTY",selected==0?0xb0:0);
   console_text(19,22,names[rygar_console_difficulty()],selected==0?0xb0:0);
   console_text(21,2,selected==1?"> LIVES":"  LIVES",selected==1?0xb0:0);
   char value[2]={'0'+rygar_console_lives(),0};console_text(21,24,value,selected==1?0xb0:0);
   console_text(23,2,selected==2?"> TEXT":"  TEXT",selected==2?0xb0:0);
   console_text(23,22,rygar_console_language()?"SPANISH":"ENGLISH",selected==2?0xb0:0);
   console_text(25,2,selected==3?"> BEZEL":"  BEZEL",selected==3?0xb0:0);
   console_text(25,24,rygar_console_bezel_enabled()?"ON":"OFF",selected==3?0xb0:0);
   console_text(27,2,selected==4?"> BACK":"  BACK",selected==4?0xb0:0);
   unsigned save=rygar_settings_status();
   console_text(29,4,save==3?"MEMORY UNAVAILABLE":save==4?"MEMORY FULL":save==5?"SAVE ERROR":"LEFT/RIGHT: CHANGE",save>=3?0xb0:0);
  }
  console_text_map_publish();
 } else {
  game_display_set(VDP2_SCRN_DISPTP_NBG0|VDP2_SCRN_DISPTP_NBG1|VDP2_SCRN_DISPTP_NBG2);
  /* Re-scan only when the engine changes a candidate text glyph. Cached
   * spans stay masked while HUD numbers and scrolling continue normally. */
  for(unsigned i=0;i<console_mask_count;i++) {
   unsigned at=console_masks[i].entry,n=console_masks[i].count,s=console_masks[i].word;
   if(memcmp(machine.ram+0x1000+at,console_removed[s],strlen(console_removed[s]))) {
    for(unsigned j=0;j<n;j++) {
     unsigned attr=machine.ram[0x1400+at+j];
     map_tile_set(2,at+j,machine.ram[0x1000+at+j]+((attr&3)<<8),attr);
    }
    console_scan=true;
   }
  }
  if(console_scan) {
   console_mask_count=0;console_scan=false;
   for(unsigned i=0;i<1024;i++) {
    unsigned ch=machine.ram[0x1000+i];
    if(ch!='I'&&ch!='1'&&ch!='C'&&ch!='O'&&ch!='P')continue;
    for(unsigned s=0;s<sizeof(console_removed)/sizeof(*console_removed);s++) {
     if(ch!=(uint8_t)console_removed[s][0])continue;
     unsigned n=strlen(console_removed[s]);
     if(i+n>1024||(machine.ram[0x1400+i]&3)||memcmp(machine.ram+0x1000+i,console_removed[s],n))continue;
     if(s==2)n+=2;if(i+n>1024)n=1024-i;
     if(console_mask_count<32) {
      console_masks[console_mask_count].entry=i;console_masks[console_mask_count].count=n;
      console_masks[console_mask_count++].word=s;
     }
    }
   }
  }
  for(unsigned i=0;i<console_mask_count;i++)for(unsigned j=0;j<console_masks[i].count;j++)
   map_tile_set(2,console_masks[i].entry+j,32,0);

 }
}
#endif
static unsigned sprites_update(const unsigned char *ram)
{
    /* Commands are zeroed once by BSS. Every submitted sprite overwrites all
     * fields it uses; the explicit END command excludes stale tail entries. */
    vdp1_cmdt_system_clip_coord_set(command_get(0));
    vdp1_cmdt_vtx_system_clip_coord_set(command_get(0),(int16_vec2_t)INT16_VEC2_INITIALIZER(319,223));
    vdp1_cmdt_local_coord_set(command_get(1));
    vdp1_cmdt_vtx_local_coord_set(command_get(1),(int16_vec2_t)INT16_VEC2_INITIALIZER(0,0));
    vdp1_cmdt_user_clip_coord_set(command_get(2));
    vdp1_cmdt_vtx_user_clip_coord_set(command_get(2),(int16_vec2_t)INT16_VEC2_INITIALIZER(32,0),(int16_vec2_t)INT16_VEC2_INITIALIZER(287,223));
    unsigned n=3;
    /* VDP1 paints back-to-front; high-address arcade sprites are on top. */
    static const uint8_t cell_layout[8][8]={
        {0,1,4,5,16,17,20,21},
        {2,3,6,7,18,19,22,23},
        {8,9,12,13,24,25,28,29},
        {10,11,14,15,26,27,30,31},
        {32,33,36,37,48,49,52,53},
        {34,35,38,39,50,51,54,55},
        {40,41,44,45,56,57,60,61},
        {42,43,46,47,58,59,62,63}
    };
    const uint16_t texture_base=((uint32_t)partitions.texture_base-VDP1_VRAM(0))>>3;
    for(int off=0x2000;off<=0x27f8;off+=8) {
#ifdef RYGAR_CONSOLE_UI
        if(rygar_console_state()==CONSOLE_OPTIONS||rygar_console_loading())break;
#endif
        const unsigned char *p=ram+off;
        if(!(p[0]&4))continue;
        const unsigned size=1<<(p[2]&3),code=(p[1]+((p[0]&0xf0)<<4))&~(size*size-1);
        const int x=p[5]-((p[3]&0x10)<<4),y=p[4]-((p[3]&0x20)<<3);
        if(x>=256 || x+(int)size*8<=0 || y>=240 || y+(int)size*8<=16)continue;
        const unsigned fx=p[0]&1,fy=p[0]&2;
        const unsigned chunk=size>=4?4:size>=2?2:1,pixels=chunk*8;
        const int stepx=fx?-(int)pixels:(int)pixels,stepy=fy?-(int)pixels:(int)pixels;
        const int x0=x+32+(fx?(int)(size-chunk)*8:0);
        int sy=y-16+(fy?(int)(size-chunk)*8:0);
        const uint16_t control=(fx?0x10:0)|(fy?0x20:0);
        const uint16_t palette=((p[3]&15)<<4)|((p[3]&0xc0)<<8);
        for(unsigned row=0;row<size;row+=chunk,sy+=stepy) {
            if(sy>=224||sy+(int)pixels<=0)continue;
            int sx=x0;
            for(unsigned col=0;col<size;col+=chunk,sx+=stepx) {
                if(sx>=288||sx+(int)pixels<=32)continue;
                if(n>=CMD_COUNT-4)fatal();
                vdp1_cmdt_t *c=command_get(n++);
                c->cmd_ctrl=control;c->cmd_pmod=0x0480;c->cmd_colr=palette;
                c->cmd_srca=(chunk==4?(0x40000>>3):chunk==2?(0x60000>>3):texture_base)+((code+cell_layout[row][col])<<2);
                c->cmd_size=((pixels/8)<<8)|pixels;c->cmd_xa=sx;c->cmd_ya=sy;
            }
        }
    }
#ifdef RYGAR_CONSOLE_UI
    if(rygar_console_paused()) {
        vdp1_cmdt_t *c=command_get(n++);memset(c,0,sizeof(*c));
        c->cmd_pmod=0x0480;c->cmd_colr=1040;
        c->cmd_srca=texture_base+(0x20000>>3);c->cmd_size=(20<<8)|48;
        c->cmd_xa=80;c->cmd_ya=88;
    }
#endif
    /* VDP2's back screen spans the whole output. Cover only the two
     * 32-pixel margins; these opaque polygons bypass the sprite user clip. */
#ifdef RYGAR_CONSOLE_UI
    if(!rygar_bezel_visible())
#endif
    for(unsigned side=0;side<2;side++) {
        const int x=side?288:0;
        vdp1_cmdt_t *c=command_get(n++);
        memset(c,0,sizeof(*c));vdp1_cmdt_polygon_set(c);
        c->cmd_pmod=0x00c0;c->cmd_colr=1024;
        const int16_vec2_t vertices[4]={{.x=x,.y=0},{.x=x+31,.y=0},
            {.x=x+31,.y=223},{.x=x,.y=223}};
        vdp1_cmdt_vtx_set(c,vertices);
    }
    vdp1_cmdt_end_set(command_get(n++));
    return n;
}
int main(void)
{
    cdfs_config_default_set();
    static cdfs_filelist_entry_t entries[24];
    cdfs_filelist_init(&filelist,entries,24); cdfs_filelist_root_read(&filelist);
    void *buffer=(void *)LWRAM(0);
#ifdef RYGAR_DIAGNOSTIC_ROUND
    load("ROUND.BIN",buffer,4);
    const unsigned diagnostic_round=*(const uint32_t *)buffer;
    if(diagnostic_round<1||diagnostic_round>27)fatal();
#endif
#ifdef RYGAR_CONSOLE_UI
    loading_show(buffer);
#endif
    load("BG.CHR",buffer,0x48000); memcpy((void *)VDP2_VRAM_ADDR(0,0),buffer,0x48000);
    load("SPR.TEX",buffer,0x20000); memcpy((void *)partitions.texture_base,buffer,0x20000);
    load("SPR16.TEX",buffer,0x20000);memcpy((void *)VDP1_VRAM(0x60000),buffer,0x20000);
    load("SPR32.TEX",buffer,0x20000);memcpy((void *)VDP1_VRAM(0x40000),buffer,0x20000);
#ifdef RYGAR_CONSOLE_UI
    load("BEZEL.CHR",buffer,RYGAR_BEZEL_CHR_BYTES);memcpy((void *)VDP2_VRAM_ADDR(2,0x9000),buffer,RYGAR_BEZEL_CHR_BYTES);
    load("BEZEL.PAL",buffer,RYGAR_BEZEL_PAL_BYTES);memcpy((void *)VDP2_VRAM_ADDR(2,0x1E000),buffer,RYGAR_BEZEL_PAL_BYTES);
    load("LATIN.CHR",buffer,640);memcpy((void *)VDP2_VRAM_ADDR(2,0x8000),buffer,640);
    load("PAUSE.TEX",buffer,PAUSE_BYTES);memcpy((void *)((uintptr_t)partitions.texture_base+0x20000),buffer,PAUSE_BYTES);
#endif
    #ifdef RYGAR_EFFECTS
    load("SFX.BIN",buffer,RYGAR_SFX_BANK_BYTES);
    rygar_effects_load(buffer);
    #endif
    /* Sector reads can round up; use the full-size LWRAM staging buffer. */
#ifdef RYGAR_NATIVE_LOGIC
    load("MAIN.BIN",buffer,0x20000);
    memcpy(program_data,(uint8_t *)buffer+0x10000,sizeof(program_data));
    rygar_reset(&machine,buffer);
    machine.bank_data=program_data;
#ifdef RYGAR_DIAGNOSTIC_ROUND
    machine.test_round_plus1=diagnostic_round;
#endif
#ifdef RYGAR_SPLIT_NATIVE
    extern const uint8_t __rygar_cold_start[],__rygar_cold_end[];
    const unsigned cold_size=(uintptr_t)__rygar_cold_end-(uintptr_t)__rygar_cold_start;
    if((uintptr_t)__rygar_cold_start!=(uintptr_t)LWRAM(RYGAR_COLD_CODE_OFFSET))fatal();
    load("COLD.BIN",(void *)__rygar_cold_start,cold_size);
    cpu_cache_purge();
#endif
#ifdef RYGAR_TEST_INPUTS
    _Static_assert(((RYGAR_TEST_INPUT_BYTES+2047U)&~2047U)<=RYGAR_AUDIO_WORK_BYTES,"Test tape exceeds temporary audio arena");
    load("INPUT.BIN",(void *)LWRAM(RYGAR_AUDIO_WORK_OFFSET),RYGAR_TEST_INPUT_BYTES);
    machine.input_tape=(const uint8_t *)LWRAM(RYGAR_AUDIO_WORK_OFFSET);
    machine.input_size=RYGAR_TEST_INPUT_BYTES;
    machine.test_round_plus1=RYGAR_TEST_START_ROUND;
#endif
    memset((void *)native_probe,0,sizeof(*native_probe));
    native_probe->magic[0]=0x52594741;native_probe->magic[1]=0x524e4154;
    memset((void *)long_probe,0,sizeof(*long_probe));
    long_probe->magic[0]=0x52594741;long_probe->magic[1]=0x52343553;
#else
    load("SCENES.BIN",buffer,SCENE_COUNT*SCENE_SIZE); memcpy(scenes,buffer,sizeof(scenes));
#endif
    for(unsigned i=0;i<CMD_COUNT;i++)memset(command_get(i),0,sizeof(vdp1_cmdt_t));
    video_init();
#ifdef RYGAR_CD_AUDIO
    rygar_music_init();
#endif
#ifdef RYGAR_NATIVE_LOGIC
#ifdef RYGAR_CONSOLE_UI
    rygar_settings_init();
    /* Complete startup and compose the menu before starting frame profiling. */
    if(!rygar_run(&machine,60000000)){checkpoint_update();fatal();}
    rygar_console_init(&machine);
#endif
    native_maps_update();
#ifdef RYGAR_CONSOLE_UI
    console_draw();
    unsigned menu_commands=sprites_update(machine.ram);
    commands_put(menu_commands);vdp1_sync_render();vdp1_sync();
    rygar_bezel_init();game_display_set(VDP2_SCRN_DISPTP_NBG0|VDP2_SCRN_DISPTP_NBG1|VDP2_SCRN_DISPTP_NBG2);
#endif
    vdp2_sync();vdp2_sync_wait();
#ifdef RYGAR_CONSOLE_UI
    uint64_t target=machine.cpu.cycles;
#else
    uint64_t target=0;
#endif
    const uint32_t frame_cycles=vdp2_tvmd_tv_standard_get()==VDP2_TVMD_TV_STANDARD_PAL?120000:100000;
    performance_probe.active=1;
    uint32_t last_present=performance_probe.vblanks;
    for (;;) {
        const uint16_t work_begin=cpu_frt_count_get();
        controls_update();
        /* Keep virtual CPU rate at 6 MHz on nominal 50/60 Hz consoles. */
#ifdef RYGAR_CONSOLE_UI
        unsigned buttons=0;
        if(digital[0].connected) {
            if(digital[0].pressed.button.up)buttons|=CONSOLE_UP;
            if(digital[0].pressed.button.down)buttons|=CONSOLE_DOWN;
            if(digital[0].pressed.button.left)buttons|=CONSOLE_LEFT;
            if(digital[0].pressed.button.right)buttons|=CONSOLE_RIGHT;
            if(digital[0].pressed.button.a)buttons|=CONSOLE_OK;
            if(digital[0].pressed.button.start)buttons|=CONSOLE_OK|CONSOLE_START;
            if(digital[0].pressed.button.b)buttons|=CONSOLE_BACK;
            if(digital[0].pressed.button.l)buttons|=CONSOLE_L;
            if(digital[0].pressed.button.r)buttons|=CONSOLE_R;
        }
        unsigned port2=digital[1].connected&&digital[1].pressed.button.start;
        if(port2)buttons|=CONSOLE_OK|CONSOLE_START;
        if((digital[0].connected&&(digital[0].pressed.raw&PERIPHERAL_DIGITAL_ALL))||
           (digital[1].connected&&(digital[1].pressed.raw&PERIPHERAL_DIGITAL_ALL)))buttons|=CONSOLE_ACTIVITY;
        int run_game=rygar_console_before(&machine,buttons,port2);
        if(run_game==2)target=machine.cpu.cycles;
        if(run_game)target+=frame_cycles;else target=machine.cpu.cycles;
#else
        target+=frame_cycles;
#endif
#ifdef RYGAR_TEST_INPUTS
        if(target>RYGAR_TEST_END_CYCLES)target=RYGAR_TEST_END_CYCLES;
#endif
        const uint16_t logic_begin=cpu_frt_count_get();
#ifdef RYGAR_CONSOLE_UI
        if(run_game && !rygar_run(&machine,target)){checkpoint_update();fatal();}
        rygar_console_after(&machine);
        if(target>machine.cpu.cycles)target=machine.cpu.cycles;
#else
        if(!rygar_run(&machine,target)){checkpoint_update();fatal();}
#endif
        const uint16_t logic_ticks=(uint16_t)(cpu_frt_count_get()-logic_begin);
        performance_probe.logic_ticks+=logic_ticks;
        if(logic_ticks>performance_probe.max_logic)performance_probe.max_logic=logic_ticks;
        const uint16_t wait_begin=cpu_frt_count_get();
        vdp1_sync_wait();
        const uint16_t wait_ticks=(uint16_t)(cpu_frt_count_get()-wait_begin);
        performance_probe.wait_ticks+=wait_ticks;
        if(wait_ticks>performance_probe.max_wait)performance_probe.max_wait=wait_ticks;
        const uint16_t draw_begin=cpu_frt_count_get();
        checkpoint_update();
        native_maps_update();
#ifdef RYGAR_CONSOLE_UI
        rygar_bezel_update();console_draw();
#endif
        const uint16_t map_end=cpu_frt_count_get();
        unsigned count=sprites_update(machine.ram);
        const uint16_t sprite_end=cpu_frt_count_get();
        commands_put(count);vdp1_sync_render();vdp1_sync();
        draw_probe.maps+=(uint16_t)(map_end-draw_begin);
        draw_probe.sprites+=(uint16_t)(sprite_end-map_end);
        draw_probe.upload+=(uint16_t)(cpu_frt_count_get()-sprite_end);
        draw_probe.cells+=count;draw_probe.frames++;
        const uint16_t draw_ticks=(uint16_t)(cpu_frt_count_get()-draw_begin);
        performance_probe.draw_ticks+=draw_ticks;
        if(draw_ticks>performance_probe.max_draw)performance_probe.max_draw=draw_ticks;
        performance_probe.frames++;
#ifdef RYGAR_CD_AUDIO
        rygar_music_update();
#endif
#ifdef RYGAR_CONSOLE_UI
        rygar_settings_update((uint16_t)(cpu_frt_count_get()-work_begin));
#endif
        smpc_peripheral_intback_issue();
        const uint32_t irq_mask=cpu_intc_mask_get();
        cpu_intc_mask_set(15);
        const uint32_t submitted_vblank=performance_probe.vblanks;
        vdp2_sync();
        cpu_intc_mask_set(irq_mask);
        const uint16_t work_ticks=(uint16_t)(cpu_frt_count_get()-work_begin);
        budget_probe.work_ticks+=work_ticks;budget_probe.frames++;
        if(work_ticks>budget_probe.max_work) {
            budget_probe.max_work=work_ticks;budget_probe.max_frame=performance_probe.frames;
            budget_probe.max_pc=machine.cpu.pc;
        }
        while(performance_probe.vblanks==submitted_vblank) { __asm__ volatile("nop"); }
        const unsigned elapsed=performance_probe.vblanks-last_present;
        last_present=performance_probe.vblanks;
        if(elapsed>1) {
            volatile drop_probe_t *drops=machine.cpu.cycles>=90000000?&drop_probe:&startup_drop_probe;
            unsigned n=drops->count;
            if(n<64) {
                drops->rows[n].frame=performance_probe.frames;
                drops->rows[n].logic=logic_ticks;drops->rows[n].draw=draw_ticks;
                drops->rows[n].wait=wait_ticks;drops->rows[n].vblanks=elapsed;
                drops->rows[n].pc=machine.cpu.pc;drops->count=n+1;
            } else drops->overflow++;
        }
        if(!performance_probe.phase_marked && machine.cpu.cycles>=90000000) {
            performance_probe.phase_vblanks=performance_probe.vblanks;
            performance_probe.phase_frames=performance_probe.frames;
            performance_probe.phase_logic=performance_probe.logic_ticks;
            performance_probe.phase_draw=performance_probe.draw_ticks;
            performance_probe.phase_wait=performance_probe.wait_ticks;
            performance_probe.phase_marked=1;
            draw_probe.phase_frames=draw_probe.frames;draw_probe.phase_maps=draw_probe.maps;
            draw_probe.phase_sprites=draw_probe.sprites;draw_probe.phase_upload=draw_probe.upload;
            draw_probe.phase_cells=draw_probe.cells;
        }
#ifdef RYGAR_TEST_INPUTS
        if(machine.cpu.cycles>=RYGAR_TEST_END_CYCLES) {
            if(machine.input_pos!=machine.input_size){machine.cpu.error=4;checkpoint_update();fatal();}
            performance_probe.active=0;
            for(;;){vdp2_sync();vdp2_sync_wait();}
        }
#endif
    }
#else
    unsigned scene=0;
    for (;;) {
        const unsigned char *ram=scenes+scene*SCENE_SIZE;
        vdp1_sync_wait();
        maps_update(ram,ram+0x3000,15);
        unsigned count=sprites_update(ram);
        vdp1_sync_cmdt_put(commands,count,0); vdp1_sync_render(); vdp1_sync();
        for (unsigned wait=0;wait<180;wait++) { vdp2_sync(); vdp2_sync_wait(); }
        scene=(scene+1)%SCENE_COUNT;
    }
#endif
}
void user_init(void)
{
    cpu_cache_purge(); cpu_cache_enable();

#ifdef RYGAR_NATIVE_LOGIC
    smpc_peripheral_init();
    cpu_frt_init(CPU_FRT_CLOCK_DIV_128);
    vdp_sync_vblank_in_set(profile_vblank,NULL);
#endif
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,VDP2_TVMD_HORZ_NORMAL_A,VDP2_TVMD_VERT_224);
    vdp2_scrn_back_color_set(BACK,RGB1555(1,0,0,0));
    vdp1_env_t env; vdp1_env_default_init(&env);
    env.sprite_type=0; env.color_mode=VDP1_ENV_COLOR_MODE_PALETTE;
    env.erase_color=(rgb1555_t){.raw=0};
    env.erase_points[0]=(int16_vec2_t){.x=0,.y=0};
    env.erase_points[1]=(int16_vec2_t){.x=319,.y=223};
    vdp1_env_set(&env);
    #ifdef RYGAR_CONSOLE_UI
    vdp1_vram_partitions_set(CMD_COUNT,0x22000,0,0);
#else
    vdp1_vram_partitions_set(CMD_COUNT,0x20000,0,0);
#endif
    vdp1_vram_partitions_get(&partitions); vdp1_sync_interval_set(0);
    vdp2_tvmd_display_set(); vdp2_sync(); vdp2_sync_wait();
}
