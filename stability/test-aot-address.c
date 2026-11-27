/* Direct regression for reported bank 3, PC 6973, in both cartridges. */
#include "gbrt.h"
#include "ppu.h"
#include <assert.h>
#include <stdio.h>
extern const uint8_t rom_data[];
extern void gb_aot_execute(GBContext*,uint16_t);
static uint8_t wr[32768],vr[16384],oa[160],hr[127],io[129],ram[8192];
static GBContext ctx;
static GBPPU ppu;
int main(void){
#ifdef SML_MONO
 ctx.model=GB_MODEL_DMG;ctx.rom_size=65536;ctx.mbc_type=1;
#else
 ctx.model=GB_MODEL_CGB;ctx.rom_size=262144;ctx.mbc_type=0x1b;
#endif
 ctx.ppu=&ppu;ctx.wram=wr;ctx.vram=vr;ctx.oam=oa;ctx.hram=hr;ctx.io=io;ctx.eram=ram;ctx.eram_size=sizeof ram;ctx.rom=rom_data;
 ppu_init(&ppu);gb_context_reset(&ctx,true);ctx.rom_bank=3;ctx.sp=0xdff0;ctx.f_z=1;ctx.hl=0xdfe6;gb_write8(&ctx,0xdfe6,0);gb_push16(&ctx,0x1234);
 gb_aot_execute(&ctx,0x6973);
 fprintf(stderr,"pc=%04x sp=%04x a=%02x hl=%04x z=%d stopped=%d bank=%d\n",ctx.pc,ctx.sp,ctx.a,ctx.hl,ctx.f_z,ctx.stopped,ctx.rom_bank);
#ifdef SML_MONO
 assert(ctx.pc==0x1234 && ctx.sp==0xdff0);
#else
 assert(ctx.pc==0x6ab9 && ctx.sp==0xdfee && ctx.a==5 && ctx.hl==0x696e && gb_read8(&ctx,0xdfe6)==0x10);
#endif
 puts("OK: bank 3 PC 6973 executes native instructions and reaches expected control transfer");return 0;
}
