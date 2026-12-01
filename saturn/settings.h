#ifndef RYGAR_SETTINGS_H
#define RYGAR_SETTINGS_H
#include <stdint.h>
typedef struct {uint8_t difficulty,lives_index,language,bezel_enabled,bezel_style;} rygar_settings_data_t;
void rygar_settings_init(void);
void rygar_settings_update(unsigned work_ticks);
unsigned rygar_settings_status(void);
void rygar_console_settings_get(rygar_settings_data_t *settings);
int rygar_console_settings_set(const rygar_settings_data_t *settings);
#endif
