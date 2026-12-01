#ifndef RYGAR_EFFECTS_H
#define RYGAR_EFFECTS_H
#include <stdint.h>
#include "effects_table.h"
void rygar_effects_load(const void *bank);
void rygar_effects_update(void);
void rygar_effects_pause(unsigned paused);
void rygar_effects_command(uint8_t code);
#endif
