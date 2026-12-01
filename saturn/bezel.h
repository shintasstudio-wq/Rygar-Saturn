#ifndef RYGAR_BEZEL_H
#define RYGAR_BEZEL_H
#define RYGAR_BEZEL_CHR_BYTES (3U*64U*224U)
#define RYGAR_BEZEL_PAL_BYTES (3U*256U*2U)
#define RYGAR_BEZEL_CHR_OFFSET 0x49000U
#define RYGAR_BEZEL_PAL_OFFSET 0x5E000U
void rygar_bezel_init(void);
void rygar_bezel_update(void);
unsigned rygar_bezel_visible(void);
#endif
