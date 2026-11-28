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
void gb_handle_interrupts(GBContext *ctx);
static void check_timer_and_irq(void) {
    const unsigned periods[] = {1024, 16, 64, 256};
    gb_write8(&ctx, 0xff40, 0);
    gb_write8(&ctx, 0xffff, 0);
    for (unsigned rate = 0; rate < 4; ++rate) {
        gb_write8(&ctx, 0xff07, 0);
        gb_write8(&ctx, 0xff04, 0);
        gb_write8(&ctx, 0xff05, 0xff);
        gb_write8(&ctx, 0xff06, 0x72);
        gb_write8(&ctx, 0xff0f, 0);
        gb_write8(&ctx, 0xff07, 4 | rate);
        gb_tick(&ctx, periods[rate] - 1);
        assert(io[5] == 0xff && !(io[15] & 4));
        gb_tick(&ctx, 1);
        assert(io[5] == 0x72 && (io[15] & 4));
        gb_tick(&ctx, periods[rate] / 2);
        gb_write8(&ctx, 0xff04, 0);
        assert(io[5] == 0x73 && !ctx.div_counter);
    }
    gb_write8(&ctx, 0xff07, 0);
    for (unsigned irq = 0; irq < 5; ++irq) {
        ctx.sp = 0xfffe;
        ctx.pc = 0x1234;
        ctx.ime = 0;
        ctx.ime_pending = 1;
        ctx.stopped = ctx.frame_done = 0;
        gb_write8(&ctx, 0xff0f, 31);
        gb_write8(&ctx, 0xffff, 31u << irq);
        gb_tick(&ctx, 4);
        assert(ctx.ime && !ctx.stopped);
        gb_tick(&ctx, 4);
        assert(ctx.stopped);
        uint32_t before = ctx.cycles;
        gb_handle_interrupts(&ctx);
        assert(!ctx.ime && ctx.pc == 0x40 + 8 * irq);
        assert(ctx.cycles - before == 20 && ctx.sp == 0xfffc);
        assert(gb_read16(&ctx, ctx.sp) == 0x1234);
        assert((io[15] & 31) == (31u ^ (1u << irq)));
    }
}

static void check_dma_and_speed(void) {
    for (unsigned i = 0; i < 160; ++i) wr[i] = i + 1;
    gb_write8(&ctx, 0xff46, 0xc0);
    if (ctx.model == GB_MODEL_DMG) {
        /* Legacy DMG reference copies the row at the register write. */
        assert(!memcmp(oa, wr, 160));
        return;
    }
    assert(ctx.dma.active && !ctx.dma.progress);
    gb_write8(&ctx, 0xc000, 0xee);
    gb_write8(&ctx, 0xff80, 0x57);
    assert(wr[0] == 1 && gb_read8(&ctx, 0xc000) == 0xff);
    assert(gb_read8(&ctx, 0xff80) == 0x57);
    gb_tick(&ctx, 636);
    assert(ctx.dma.active && ctx.dma.progress == 159);
    gb_tick(&ctx, 4);
    assert(!ctx.dma.active && !memcmp(oa, wr, 160));
    for (unsigned pass = 0; pass < 2; ++pass) {
        gb_write8(&ctx, 0xff4d, 1);
        gb_stop(&ctx);
        unsigned delay = pass ? 131076 : 262152;
        assert(ctx.halted && ctx.speed_switch_halt == (int)delay);
        assert((io[0x4d] & 0x81) == (pass ? 0 : 0x80));
        assert(ctx.div_counter == 0);
        gb_tick(&ctx, delay - 4);
        assert(ctx.halted && ctx.speed_switch_halt == 4);
        gb_tick(&ctx, 4);
        assert(!ctx.halted && !ctx.speed_switch_halt);
        gb_write8(&ctx, 0xff51, 0xc0);
        gb_write8(&ctx, 0xff52, 0);
        gb_write8(&ctx, 0xff53, 0);
        gb_write8(&ctx, 0xff54, 0);
        uint32_t before = ctx.cycles;
        gb_write8(&ctx, 0xff55, 1);
        assert(ctx.cycles - before == (pass ? 64u : 128u));
        assert(!memcmp(vr, wr, 32));
    }
}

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
    check_timer_and_irq();
    check_dma_and_speed();
    memset(ram,0xa5,sizeof ram); game_import_save(ram);
    assert(game_start()); int16_t samples[AUDIO_FRAMES_MAX*2];
    for(int i=0;i<10;i++) assert(game_frame(0,samples));
    game_export_save(ram); assert(ram[0]==0xa5 && ram[8191]==0xa5);
    assert(game_start()); game_export_save(ram); assert(ram[0]==0xa5);
    game_stop(); puts("OK: cartridge banks, 8 KiB SRAM, reset and frames");
    return 0;
}
