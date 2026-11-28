#include "gbrt.h"
#include "ppu.h"
#include "minigb_apu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
extern void gb_tick_reference(GBContext*,uint32_t);
typedef struct { GBContext ctx;GBPPU ppu;struct minigb_apu_ctx apu;uint8_t wram[32768],vram[16384],oam[160],hram[127],io[129],eram[8192]; } Machine;
static Machine a,b;static uint8_t rom[65536];static uint32_t seed=0x8a98a2e1;
static uint32_t random32(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
static void bind(Machine *m){m->ctx.ppu=&m->ppu;m->ctx.apu=&m->apu;m->ctx.wram=m->wram;m->ctx.vram=m->vram;m->ctx.oam=m->oam;m->ctx.hram=m->hram;m->ctx.io=m->io;m->ctx.eram=m->eram;m->ctx.eram_size=sizeof m->eram;m->ctx.rom=rom;m->ctx.rom_size=sizeof rom;}
static void check(void){GBContext c=b.ctx;c.ppu=a.ctx.ppu;c.apu=a.ctx.apu;c.wram=a.ctx.wram;c.vram=a.ctx.vram;c.oam=a.ctx.oam;c.hram=a.ctx.hram;c.io=a.ctx.io;c.eram=a.ctx.eram;assert(!memcmp(&a.ctx,&c,sizeof c));assert(!memcmp(&a.ppu,&b.ppu,sizeof a.ppu));assert(!memcmp(&a.apu,&b.apu,sizeof a.apu));assert(!memcmp(a.wram,b.wram,sizeof a.wram));assert(!memcmp(a.vram,b.vram,sizeof a.vram));assert(!memcmp(a.oam,b.oam,sizeof a.oam));assert(!memcmp(a.hram,b.hram,sizeof a.hram));assert(!memcmp(a.io,b.io,sizeof a.io));assert(!memcmp(a.eram,b.eram,sizeof a.eram));}
int main(void){for(unsigned i=0;i<sizeof rom;i++)rom[i]=random32();for(int model=0;model<2;model++){
 memset(&a,0,sizeof a);bind(&a);a.ctx.model=model?GB_MODEL_CGB:GB_MODEL_DMG;ppu_init(&a.ppu);gb_context_reset(&a.ctx,true);for(unsigned i=0;i<sizeof a.wram;i++)a.wram[i]=random32();for(unsigned i=0;i<sizeof a.vram;i++)a.vram[i]=random32();a.ppu.skip_pixels=false;
 for(unsigned i=0;i<100000;i++){
  if(i%37==0){a.io[7]=random32()&7;a.io[5]=random32();a.io[6]=random32();a.io[0x0f]=random32()&31;a.io[0x80]=random32()&31;a.ctx.ime=random32()&1;a.ctx.ime_pending=random32()&1;}
  if(i%97==0){a.ctx.dma.active=1;a.ctx.dma.progress=0;a.ctx.dma.cycles_remaining=640;a.ctx.dma.source_high=0xc0;}
  if(i%173==0){a.ctx.speed_switch_halt=8+(random32()&63);a.ctx.halted=1;}
  if(i%257==0){a.ctx.rtc.active=random32()&1;a.ctx.rtc.last_time=4194200;}
  if(i%211==0&&model)a.io[0x4d]^=0x80;
  if(i%317==0)a.ppu.lcdc^=0x80;
  if(i%131==0)a.ctx.div_counter=0xfff8;
  if(a.ctx.frame_done){a.ctx.frame_done=0;a.ppu.frame_ready=false;}
  a.ctx.stopped=0;
  b=a;bind(&b);uint32_t cycles=(random32()%7)*4+4;
  gb_tick_reference(&a.ctx,cycles);gb_tick(&b.ctx,cycles);check();
 }
 }puts("200,000 DMG/CGB ticks: CPU, PPU, APU, DMA, RTC, timer, RAM and IRQ state identical");return 0;}
