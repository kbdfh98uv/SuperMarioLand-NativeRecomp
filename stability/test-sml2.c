#include "game.h"
#include "gbrt.h"
#include "ppu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
/* Synthetic cartridge: loop at entry, marker at bank 31. No game data. */
#ifndef SML_MONO
const uint8_t rom_data[1048576] = { [0x100]=0x18, [0x101]=0xfe, [0x143]=0xc0,
    [0x147]=0x1b, [0x148]=5, [0x149]=2, [63*16384]=0x73, [16384]=0x42 };
#else
const uint8_t rom_data[524288] = { [0x100]=0x18, [0x101]=0xfe,
    [0x147]=3, [0x148]=4, [0x149]=2, [31*16384]=0x73, [16384]=0x42 };
#endif
const size_t rom_size=sizeof rom_data;
static uint8_t wr[32768], vr[16384], oa[160], hr[127], io[129], ram[8192];
static GBContext ctx;
static GBPPU ppu;
int main(void) {
    ctx.model=rom_data[0x143] ? GB_MODEL_CGB : GB_MODEL_DMG;
    ctx.ppu=&ppu; ctx.wram=wr; ctx.vram=vr;
    ctx.oam=oa; ctx.hram=hr; ctx.io=io; ctx.eram=ram; ctx.eram_size=sizeof ram;
    ctx.rom=rom_data; ctx.rom_size=rom_size; ctx.mbc_type=rom_data[0x147];
    ppu_init(&ppu); gb_context_reset(&ctx,true);
#ifndef SML_MONO
    assert(ppu.cgb_mode);
    gb_write8(&ctx,0x2000,63); assert(gb_read8(&ctx,0x4000)==0x73);
    gb_write8(&ctx,0x3000,1); assert(gb_read8(&ctx,0x4000)==0x73);
    gb_write8(&ctx,0x2000,0); assert(gb_read8(&ctx,0x4100)==0x18);
#else
    assert(ctx.a==1 && !ppu.cgb_mode);
    gb_write8(&ctx,0x2000,31); assert(gb_read8(&ctx,0x4000)==0x73);
    gb_write8(&ctx,0x4000,3); assert(gb_read8(&ctx,0x4000)==0x73);
    gb_write8(&ctx,0x2000,0); assert(gb_read8(&ctx,0x4000)==0x42);
    gb_write8(&ctx,0x6000,1); assert(gb_read8(&ctx,0x0100)==0x18);
#endif
    gb_write8(&ctx,0x0000,0x0a); gb_write8(&ctx,0xa000,0x55);
    gb_write8(&ctx,0x4000,2); assert(gb_read8(&ctx,0xa000)==0x55);
    gb_write8(&ctx,0x0000,0); assert(gb_read8(&ctx,0xa000)==0xff);
    memset(ram,0xa5,sizeof ram); game_import_save(ram);
    assert(game_start()); int16_t samples[AUDIO_FRAMES_MAX*2];
    for(int i=0;i<10;i++) assert(game_frame(0,samples));
    game_export_save(ram); assert(ram[0]==0xa5 && ram[8191]==0xa5);
    assert(game_start()); game_export_save(ram); assert(ram[0]==0xa5);
    game_stop(); puts("OK: cartridge banks, 8 KiB SRAM, reset and frames");
    return 0;
}
