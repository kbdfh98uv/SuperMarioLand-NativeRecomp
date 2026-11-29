#ifndef NATIVE_GAME_H
#define NATIVE_GAME_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
enum { GAME_WIDTH = 160, GAME_HEIGHT = 144, AUDIO_FRAMES_MAX = 370 };
enum { PAD_A = 1, PAD_B = 2, PAD_SELECT = 4, PAD_START = 8,
       PAD_RIGHT = 16, PAD_LEFT = 32, PAD_UP = 64, PAD_DOWN = 128 };
extern const uint8_t *game_shades;
extern const uint32_t *game_rgb;
#ifdef DX_EXTERNAL_ROM
bool game_load_rom(const uint8_t *data, size_t length);
#endif
extern const uint32_t dmg_palette[4];
enum { GAME_SAVE_SIZE = 8192 };
void game_import_save(const uint8_t *data);
void game_export_save(uint8_t *data);
bool game_start(void);
void game_stop(void);
void game_set_light_mode(bool enabled);
/* Draw one in stride frames; all guest state and audio still advance. */
void game_set_draw_stride(unsigned stride);
/* audio may be NULL; APU state and guest timing are still advanced. */
bool game_frame(uint8_t buttons, int16_t *audio);
#ifdef SML_WIN_PROFILE
extern uint32_t (*game_profile_now)(void);
extern uint32_t game_profile_cpu,game_profile_apu;
#endif
#endif
