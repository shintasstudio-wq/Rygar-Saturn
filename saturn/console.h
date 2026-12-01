#ifndef RYGAR_CONSOLE_H
#define RYGAR_CONSOLE_H
#include "engine/z80.h"
enum {CONSOLE_UP=1,CONSOLE_DOWN=2,CONSOLE_LEFT=4,CONSOLE_RIGHT=8,CONSOLE_OK=16,CONSOLE_BACK=32,CONSOLE_START=64,CONSOLE_ACTIVITY=128,CONSOLE_L=256,CONSOLE_R=512};
enum {CONSOLE_TITLE,CONSOLE_OPTIONS,CONSOLE_STARTING,CONSOLE_PLAYING,CONSOLE_DEMO};
void rygar_console_init(rygar_machine_t *machine);
int rygar_console_before(rygar_machine_t *machine,unsigned buttons,unsigned port2);
void rygar_console_after(rygar_machine_t *machine);
unsigned rygar_console_state(void);
unsigned rygar_console_paused(void);
unsigned rygar_console_continue_active(void);
unsigned rygar_console_loading(void);
unsigned rygar_console_selection(void);
unsigned rygar_console_difficulty(void);
unsigned rygar_console_lives(void);
unsigned rygar_console_language(void);
unsigned rygar_console_bezel_enabled(void);
unsigned rygar_console_bezel_style(void);
unsigned rygar_console_title_duration(void);
#endif
