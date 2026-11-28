#include "gbrt.h"
#include "ppu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
extern void ppu_test_reference_scanline(GBPPU*,GBContext*);
static GBPPU reference,fast;
static GBContext ctx;
static uint8_t vram[16384],oam[160];
static uint32_t seed=0x3d83bc11;
static unsigned next(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
int main(void){
 ctx.vram=vram;ctx.oam=oam;
 ppu_init(&reference);
 for(unsigned i=0;i<sizeof vram;i++)vram[i]=next();
 for(unsigned i=0;i<32;i++){reference.bg_rgb[i]=next();reference.obj_rgb[i]=next();}
 for(unsigned t=0;t<20000;t++){
  reference.cgb_mode=true;reference.ly=t%144;
  reference.lcdc=next();reference.wx=next();reference.wy=next();reference.scx=next();reference.scy=next();
  reference.window_line=next()%144;reference.window_triggered=next()&1;
  for(unsigned i=0;i<sizeof oam;i++)oam[i]=next();
  for(unsigned i=0;i<32;i++){unsigned at=next()&16383;vram[at]=next();}
  fast=reference;
  ppu_test_reference_scanline(&reference,&ctx);
  ppu_render_scanline(&fast,&ctx);
  unsigned base=reference.ly*GB_SCREEN_WIDTH;
  assert(!memcmp(reference.framebuffer+base,fast.framebuffer+base,GB_SCREEN_WIDTH));
  assert(!memcmp(reference.rgb_framebuffer+base,fast.rgb_framebuffer+base,GB_SCREEN_WIDTH*sizeof(uint32_t)));
  assert(reference.window_line==fast.window_line&&reference.window_triggered==fast.window_triggered);
 }
 puts("20,000 CGB scanlines: original pixel path and tile spans identical");
}
