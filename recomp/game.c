#include "game.h"
#include "gbrt.h"
#ifdef DX_EXTERNAL_ROM
static const uint8_t *rom_data;
static size_t rom_size;
bool game_load_rom(const uint8_t *data, size_t length) {
    if (!data || length != 262144 || data[0x143] != 0xc0 || data[0x147] != 0x1b || data[0x148] != 3 || data[0x149] != 2) return false;
    rom_data=data; rom_size=length; return true;
}
#endif
#include "ppu.h"
#include "minigb_apu.h"
#include <string.h>

_Static_assert(GAME_WIDTH == GB_SCREEN_WIDTH && GAME_HEIGHT == GB_SCREEN_HEIGHT,
               "The platform framebuffer must match the PPU.");
_Static_assert(AUDIO_FRAMES_MAX == AUDIO_SAMPLES + 1,
               "Each stereo frame needs one extra sample for interpolation.");

#ifndef DX_EXTERNAL_ROM
extern const uint8_t rom_data[];
extern const size_t rom_size;
#endif
/* Battery-backed editions use the cartridge SRAM. Retain it across in-game resets. */
static uint8_t cart_ram[GAME_SAVE_SIZE];
void game_import_save(const uint8_t *data) { memcpy(cart_ram, data, sizeof cart_ram); }
void game_export_save(uint8_t *data) { memcpy(data, cart_ram, sizeof cart_ram); }
const uint32_t *game_rgb;
static struct {
    GBContext cpu;
    GBPPU ppu;
    struct minigb_apu_ctx apu;
    uint8_t wram[32768], vram[16384], oam[160], hram[127], io[129];
} machine;
static GBContext *const game = &machine.cpu;
const uint8_t *game_shades;
uint8_t g_joypad_buttons = 0xff, g_joypad_dpad = 0xff;
static unsigned draw_stride=1, draw_countdown;
#ifdef SML_WIN_PROFILE
uint32_t (*game_profile_now)(void);
uint32_t game_profile_cpu,game_profile_apu;
#endif

bool game_start(void)
{
#if defined(SML2) && !defined(SML_MONO)
    if (rom_size != 1048576 || rom_data[0x143] != 0xc0 || rom_data[0x147] != 0x1b ||
        rom_data[0x148] != 5 || rom_data[0x149] != 2) return false;
#elif defined(SML2)
    if (rom_size != 524288 || rom_data[0x147] != 3 || rom_data[0x148] != 4 || rom_data[0x149] != 2) return false;
#elif defined(SML_MONO)
    if (rom_size != 65536 || rom_data[0x147] != 1 || rom_data[0x148] != 1 || rom_data[0x149] != 0) return false;
#else
    if (rom_size != 262144 || rom_data[0x143] != 0xc0 || rom_data[0x147] != 0x1b || rom_data[0x148] != 3 || rom_data[0x149] != 2) return false;
#endif
    memset(&machine, 0, sizeof machine);
#ifdef SML_MONO
    game->model = GB_MODEL_DMG;
#else
    game->model = GB_MODEL_CGB;
#endif
    game->ppu = &machine.ppu;
    game->apu = &machine.apu;
    game->wram = machine.wram;
    game->vram = machine.vram;
    game->oam = machine.oam;
    game->hram = machine.hram;
    game->io = machine.io;
    game->rom = rom_data;
    game->rom_size = rom_size;
#if !defined(SML_MONO) || defined(SML2)
    game->eram = cart_ram;
    game->eram_size = sizeof cart_ram;
#endif
    game->mbc_type = rom_data[0x147];
    ppu_init(&machine.ppu);
    gb_context_reset(game, true);
    game->rtc.active = false;
    game_shades = machine.ppu.framebuffer;
    game_rgb = machine.ppu.rgb_framebuffer;
    g_joypad_buttons = g_joypad_dpad = 0xff;
    draw_countdown = 0;
    return true;
}

void game_stop(void)
{
    game_shades = NULL;
    game_rgb = NULL;
}

void game_set_draw_stride(unsigned stride)
{
    draw_stride = stride ? stride : 1;
    draw_countdown = 0;
}

void game_set_light_mode(bool enabled)
{
    game_set_draw_stride(enabled ? 2 : 1);
}

bool game_frame(uint8_t buttons, int16_t *audio)
{
    uint8_t new_buttons = (uint8_t)~(buttons & 0x0f);
    uint8_t new_pad = (uint8_t)~(buttons >> 4);
    uint8_t select = game->io[0];
    if ((!(select & 0x20) && (g_joypad_buttons & ~new_buttons)) ||
        (!(select & 0x10) && (g_joypad_dpad & ~new_pad))) {
        game->io[0x0f] |= 0x10;
        game->halted = 0;
    }
    g_joypad_buttons = new_buttons;
    g_joypad_dpad = new_pad;

    bool draw = draw_countdown == 0;
    machine.ppu.skip_pixels = !draw;
#ifdef SML_WIN_PROFILE
    uint32_t stamp=game_profile_now?game_profile_now():0;
#endif
    gb_run_frame(game);
#ifdef SML_WIN_PROFILE
    if(game_profile_now){uint32_t t=game_profile_now();game_profile_cpu+=t-stamp;stamp=t;}
#endif
    minigb_apu_audio_callback(game->apu, audio);
#ifdef SML_WIN_PROFILE
    if(game_profile_now)game_profile_apu+=game_profile_now()-stamp;
#endif
    if (audio) {
        audio[AUDIO_SAMPLES_TOTAL] = audio[AUDIO_SAMPLES_TOTAL - 2];
        audio[AUDIO_SAMPLES_TOTAL + 1] = audio[AUDIO_SAMPLES_TOTAL - 1];
    }
    if (draw) draw_countdown = draw_stride - 1;
    else --draw_countdown;
    return draw;
}
#ifdef SML_TEST_HOOKS
/* Read-only guest memory observation for native replay tests. Never in release. */
uint8_t game_test_peek(uint16_t addr){return gb_read8(game,addr);}
#endif
