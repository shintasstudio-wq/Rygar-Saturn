#ifndef RYGAR_MUSIC_H
#define RYGAR_MUSIC_H
#include <stdint.h>
void rygar_audio_command(uint8_t code);
void rygar_music_init(void);
void rygar_music_update(void);
void rygar_music_pause(unsigned paused);
#endif
