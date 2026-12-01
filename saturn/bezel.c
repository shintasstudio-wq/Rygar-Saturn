/* Static side artwork lives entirely in spare VDP2 RAM. */
#include <yaul.h>
#include <string.h>
#include "console.h"
#include "bezel.h"
#include "console_config.h"
#if RYGAR_CONSOLE_TEST == 6
static volatile struct {uint32_t magic[2],frames,enabled,style,changes,disabled_frames,seen_mask,paused_changes,toggles;} probe={.magic={0x52594742,0x455A454C}};
static unsigned previous_enabled=1;
#endif
#define CHARS VDP2_VRAM_ADDR(2,0x9000)
#define PALETTES VDP2_VRAM_ADDR(2,0x1E000)
#define EMPTY VDP2_VRAM_ADDR(2,0x8FC0)
#define MAP(n) VDP2_VRAM_ADDR(3,0x10000+(n)*0x4000)
static unsigned ready,last_style=3,last_paused=2;
static const vdp2_scrn_cell_format_t format={
 .scroll_screen=VDP2_SCRN_NBG3,.ccc=VDP2_SCRN_CCC_PALETTE_256,
 .char_size=VDP2_SCRN_CHAR_SIZE_1X1,.pnd_size=2,
 .aux_mode=VDP2_SCRN_AUX_MODE_0,.plane_size=VDP2_SCRN_PLANE_SIZE_1X1,
 .cpd_base=VDP2_VRAM_ADDR(0,0),.palette_base=VDP2_CRAM_MODE_1_OFFSET(0,0,0)};
_Static_assert(0x48000+640<=0x48FC0,"Bezel overlaps Latin characters");
_Static_assert(RYGAR_BEZEL_CHR_OFFSET+RYGAR_BEZEL_CHR_BYTES<=RYGAR_BEZEL_PAL_OFFSET,"Bezel palette overlap");
_Static_assert(RYGAR_BEZEL_PAL_OFFSET+RYGAR_BEZEL_PAL_BYTES<=0x60000,"Bezel overlaps game maps");
_Static_assert(0x70000+3*0x4000<=0x80000,"Bezel maps exceed VDP2");
unsigned rygar_bezel_visible(void){return ready&&rygar_console_bezel_enabled()&&!rygar_console_loading();}
void rygar_bezel_update(void)
{
 if(!ready)return;
 unsigned style=rygar_console_bezel_style(),paused=rygar_console_paused();
#if RYGAR_CONSOLE_TEST == 6
 unsigned enabled=rygar_console_bezel_enabled();probe.frames++;probe.enabled=enabled;probe.style=style;
 if(!enabled)probe.disabled_frames++;else probe.seen_mask|=1U<<style;
 if(last_style<3&&style!=last_style){probe.changes++;if(paused)probe.paused_changes++;}
 if(enabled!=previous_enabled){probe.toggles++;previous_enabled=enabled;}
#endif
 if(style!=last_style){for(unsigned p=0;p<4;p++)vdp2_scrn_map_plane_set(&format,p,MAP(style));last_style=style;}
 if(paused!=last_paused){
  const volatile uint16_t *src=(const volatile uint16_t *)PALETTES;
  volatile uint16_t *dst=(volatile uint16_t *)VDP2_CRAM_MODE_1_OFFSET(0,0,0);
  for(unsigned i=0;i<768;i++){unsigned c=src[i];dst[1280+i]=paused?0x8000|((c&0x7BDE)>>1):c;}
  last_paused=paused;
 }
}
void rygar_bezel_init(void)
{
 memset((void *)EMPTY,0,64);
 for(unsigned style=0;style<3;style++){
  volatile uint32_t *map=(volatile uint32_t *)MAP(style);
  const uint32_t palette=(80+style*16)<<16;
  for(unsigned i=0;i<4096;i++)map[i]=palette|(0x48FC0/32);
  for(unsigned y=0;y<28;y++)for(unsigned side=0;side<2;side++)for(unsigned x=0;x<4;x++)
   map[y*64+(side?36:0)+x]=palette|(RYGAR_BEZEL_CHR_OFFSET/32+style*448+(y*8+side*4+x)*2);
 }
 const vdp2_scrn_normal_map_t map={.plane_a=MAP(0),.plane_b=MAP(0),.plane_c=MAP(0),.plane_d=MAP(0)};
 vdp2_scrn_cell_format_set(&format,&map);vdp2_scrn_priority_set(VDP2_SCRN_NBG3,7);
 vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG3,0);vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG3,0);
 ready=1;rygar_bezel_update();
}
