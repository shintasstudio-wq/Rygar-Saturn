#ifndef RYGAR_SETTINGS_CODEC_H
#define RYGAR_SETTINGS_CODEC_H
#include "settings.h"
#include <string.h>
#define RYGAR_SETTINGS_BYTES 20U
static inline int rygar_settings_valid(const rygar_settings_data_t *s){return s->difficulty<4&&s->lives_index<4&&s->language<2&&s->bezel_enabled<2&&s->bezel_style<3;}
static inline uint32_t rygar_settings_checksum(const uint8_t *p){uint32_t h=2166136261U;for(unsigned i=0;i<16;i++)h=(h^p[i])*16777619U;return h;}
static inline void rygar_settings_encode(uint8_t out[20],const rygar_settings_data_t *s){memset(out,0,20);memcpy(out,"RYGARCFG",8);out[8]=1;out[9]=s->difficulty;out[10]=s->lives_index;out[11]=s->language;out[12]=s->bezel_enabled;out[13]=s->bezel_style;uint32_t h=rygar_settings_checksum(out);for(unsigned i=0;i<4;i++)out[16+i]=h>>(24-8*i);}
static inline int rygar_settings_decode(rygar_settings_data_t *s,const uint8_t in[20]){if(memcmp(in,"RYGARCFG",8)||in[8]!=1||in[14]||in[15])return 0;uint32_t h=0;for(unsigned i=0;i<4;i++)h=(h<<8)|in[16+i];if(h!=rygar_settings_checksum(in))return 0;rygar_settings_data_t v={in[9],in[10],in[11],in[12],in[13]};if(!rygar_settings_valid(&v))return 0;*s=v;return 1;}
#endif
