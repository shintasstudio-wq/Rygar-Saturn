#ifndef RYGAR_TEXT_H
#define RYGAR_TEXT_H
#include <stdint.h>
/* Pure presentation: no writes to game RAM or ROM. Returns translated phrase+1. */
unsigned rygar_text_row(const uint8_t *ram,unsigned row,uint16_t codes[32],uint8_t attrs[32]);
#endif
