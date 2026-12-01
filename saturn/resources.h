#ifndef RYGAR_RESOURCES_H
#define RYGAR_RESOURCES_H
/* LWRAM is CD staging during boot; these allocations apply after all loads.
 * Fixed-ROM data occupies 00000..0BFFF after bank data is copied to HWRAM.
 * The now-unused ROM staging tail can hold the video command buffer.
 * HWRAM is the SDK heap/stack domain.
 * Keep the audio arena independent of validation snapshots and video assets. */
#define RYGAR_CHECKPOINT_45_OFFSET 0x40000U
#define RYGAR_CHECKPOINT_21_OFFSET 0x44000U
#define RYGAR_BACKUP_WORK_OFFSET   0x10000U /* BIOS driver/workspace in released ROM staging. */
#define RYGAR_ENDING_OFFSET        0x18000U /* Diagnostic-only snapshot after bank copy. */
#define RYGAR_COMMANDS_OFFSET      0x0C000U
#define RYGAR_AUDIO_WORK_OFFSET    0x20000U
#define RYGAR_AUDIO_WORK_BYTES     0x20000U
#define RYGAR_COLD_CODE_OFFSET     0x48000U
#define RYGAR_LWRAM_BYTES          0x100000U
#define RYGAR_SOUND_RAM_BYTES      0x80000U /* Includes future 68000 driver + samples. */
_Static_assert(RYGAR_AUDIO_WORK_OFFSET+RYGAR_AUDIO_WORK_BYTES<=RYGAR_LWRAM_BYTES,"Audio arena exceeds LWRAM");
#endif
