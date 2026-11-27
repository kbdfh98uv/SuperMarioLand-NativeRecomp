#include "game.h"
#include "gbrt.h"
#include "ppu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char rom[262144];
static unsigned char wr[32768], vr[16384], oa[160], hr[127], io[129], ram[8192];
static GBContext ctx;
static GBPPU ppu;
int main(void) {
    ctx.model=GB_MODEL_CGB; ctx.ppu=&ppu; ctx.wram=wr; ctx.vram=vr; ctx.oam=oa; ctx.hram=hr; ctx.io=io; ctx.eram=ram; ctx.eram_size=sizeof ram; ctx.rom=rom; ctx.rom_size=sizeof rom; ctx.mbc_type=0x1b;
    ppu_init(&ppu); gb_context_reset(&ctx,true);
    assert(ctx.a==0x11 && ppu.cgb_mode);
    gb_write8(&ctx,0xff4f,1); gb_write8(&ctx,0x8000,0xff); gb_write8(&ctx,0x9800,0x0b); // tile bank 1, palette 3
    gb_write8(&ctx,0xff4f,0); gb_write8(&ctx,0x9800,0);
    gb_write8(&ctx,0xff68,0x80|26); gb_write8(&ctx,0xff69,0x1f); gb_write8(&ctx,0xff69,0);
    ppu.ly=0; ppu_render_scanline(&ppu,&ctx); assert(ppu.rgb_framebuffer[0]==0xffff0000u);
    gb_write8(&ctx,0xff68,0x80|26); gb_write8(&ctx,0xff69,0xe0); gb_write8(&ctx,0xff69,3);
    ppu_render_scanline(&ppu,&ctx); assert(ppu.rgb_framebuffer[0]==0xff00ff00u);
    gb_write8(&ctx,0x0000,0x0a); gb_write8(&ctx,0xa000,0x55); assert(gb_read8(&ctx,0xa000)==0x55);
    rom[15*16384]=0x73; gb_write8(&ctx,0x2000,15); assert(gb_read8(&ctx,0x4000)==0x73);
    ppu.mode=PPU_MODE_OAM; ppu.mode_cycles=0; gb_tick(&ctx,40); assert(ppu.mode_cycles==40);
    gb_write8(&ctx,0xff4d,1); gb_stop(&ctx); assert((gb_read8(&ctx,0xff4d)&0x81)==0x80);
    ppu.mode=PPU_MODE_OAM; ppu.mode_cycles=0; gb_tick(&ctx,40); assert(ppu.mode_cycles==20);
    // LCD off must immediately expose mode 0, not a stale STAT mode 2/3.
    ppu.mode=PPU_MODE_OAM;ppu.stat=0x42;ppu.lcdc=0x91;
    gb_write8(&ctx,0xff40,0);assert((gb_read8(&ctx,0xff41)&3)==0 && gb_read8(&ctx,0xff44)==0);
    gb_write8(&ctx,0x3000,1);assert(ctx.rom_bank<16);
    // Simple external cartridge with an infinite JR at entry; frames must still complete.
    memset(rom,0,sizeof rom); rom[0x100]=0x18; rom[0x101]=0xfe; rom[0x143]=0xc0;rom[0x147]=0x1b;rom[0x148]=3;rom[0x149]=2;
    assert(game_load_rom(rom,sizeof rom)); assert(game_start()); int16_t samples[AUDIO_FRAMES_MAX*2];
    for(int i=0;i<120;i++) assert(game_frame(0,samples));
    game_set_light_mode(true); assert(game_frame(0,samples)); assert(!game_frame(0,samples)); game_stop();
    puts("OK: CGB palettes, VRAM bank, MBC5, SRAM, double-speed PPU, 120 frames, light mode"); return 0;
}
