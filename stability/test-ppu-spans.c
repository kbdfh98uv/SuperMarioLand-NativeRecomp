#include "gbrt.h"
#include "ppu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
extern void ppu_test_reference_scanline(GBPPU*,GBContext*);
extern void ppu_test_dmg_reference_scanline(GBPPU*,GBContext*);
static GBPPU reference,fast;
static GBContext ctx;
static uint8_t vram[16384],oam[160],wram[32768],io[129];
static uint32_t seed=0x3d83bc11;
static unsigned next(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
static void compare_line(void){
 if(reference.cgb_mode) ppu_test_reference_scanline(&reference,&ctx);
 else ppu_test_dmg_reference_scanline(&reference,&ctx);
 ppu_render_scanline(&fast,&ctx);
 unsigned base=reference.ly*GB_SCREEN_WIDTH;
 assert(!memcmp(reference.framebuffer+base,fast.framebuffer+base,GB_SCREEN_WIDTH));
 if(reference.cgb_mode) assert(!memcmp(reference.rgb_framebuffer+base,fast.rgb_framebuffer+base,GB_SCREEN_WIDTH*sizeof(uint32_t)));
 assert(reference.window_line==fast.window_line&&reference.window_triggered==fast.window_triggered);
}
static void directed(void){
 /* Consecutive scanlines carry window state, with register changes between lines. */
 for(unsigned wx=0;wx<=166;wx+=(wx<7?1:159)){
  ppu_init(&reference);reference.cgb_mode=true;reference.wy=3;reference.wx=wx;fast=reference;
  for(unsigned y=0;y<144;y++){
   reference.ly=fast.ly=y;
   reference.scx=fast.scx=(y*29+251)&255;
   reference.scy=fast.scy=(y*13+249)&255;
   reference.lcdc=fast.lcdc=0xa3|((y&1)?0x08:0)|((y&2)?0x10:0)|((y&4)?0x40:0);
   compare_line();
   assert(fast.window_line==(y<3?0:y-2));
  }
 }
 /* Explicit independent color/priority oracle: bank 1, X/Y flip, nonzero BG. */
 memset(vram,0,sizeof vram);memset(oam,0,sizeof oam);
 ppu_init(&reference);reference.cgb_mode=true;reference.ly=0;reference.lcdc=0x93;
 reference.bg_rgb[1]=0xff112233;reference.obj_rgb[2]=0xffaabbcc;
 vram[0x1800]=1;vram[0x3800]=BG_ATTR_VRAM_BANK|BG_ATTR_FLIP_X|BG_ATTR_FLIP_Y|BG_ATTR_PRIORITY;
 vram[0x2000+16+14]=1; /* flipped row and bit: color 1 at screen x=0 */
 oam[0]=16;oam[1]=8;oam[2]=2;vram[2*16+1]=0xff; /* sprite color 2 */
 fast=reference;compare_line();
 assert(fast.rgb_framebuffer[0]==0xff112233); /* BG priority */
 assert(fast.rgb_framebuffer[1]==0xffaabbcc); /* BG zero is transparent to sprite */
 reference.lcdc&=~LCDC_BG_ENABLE;fast=reference;compare_line();
 assert(fast.rgb_framebuffer[0]==0xffaabbcc); /* master priority disabled */
 puts("Directed CGB: scroll changes, WX 0..7/166, LCDC maps/addressing, bank 1 flips and BG priority OK");
}
/* Exercise all invalidation writers, including a partially completed CGB DMA. */
static void dma_cache(void){
 ctx.wram=wram;ctx.io=io;
 for(unsigned model=0;model<2;model++){
  ppu_init(&reference);ppu_init(&fast);memset(oam,0,sizeof oam);memset(wram,0,sizeof wram);
  ctx.ppu=&fast;ctx.model=model?GB_MODEL_CGB:GB_MODEL_DMG;
  reference.cgb_mode=fast.cgb_mode=model;reference.lcdc=fast.lcdc=0x12;reference.ly=fast.ly=20;
  /* LCD off during explicit render/tick so a tick cannot render another line. */
  compare_line();assert(fast.sprite_list_height==8&&!fast.sprite_counts[20]);
  wram[0]=36;wram[1]=8;wram[2]=1;
  gb_write8(&ctx,0xff46,0xc0);
  if(model){gb_tick(&ctx,4);assert(ctx.dma.active&&ctx.dma.progress==1);}
  assert(!fast.sprite_list_height);compare_line();assert(fast.sprite_counts[20]==1);
  if(model){gb_tick(&ctx,4);assert(fast.sprite_list_height==8);gb_tick(&ctx,632);assert(!ctx.dma.active);}
  compare_line();assert(fast.sprite_counts[20]==1);
  gb_write8(&ctx,0xfe01,100);assert(fast.sprite_list_height==8);compare_line();
  gb_write8(&ctx,0xfe00,0);assert(!fast.sprite_list_height);compare_line();assert(!fast.sprite_counts[20]);
  /* First ten Y matches consume all slots even if invisible horizontally. */
  for(unsigned i=0;i<40;i++){gb_write8(&ctx,0xfe00+i*4,36);gb_write8(&ctx,0xfe01+i*4,i<10?0:8);}
  compare_line();assert(fast.sprite_counts[20]==10);
  for(unsigned i=0;i<10;i++)assert(fast.sprite_indices[20][i]==i);
  ppu_reset(&fast);assert(!fast.sprite_list_height);
 }
 puts("DMA partial/completed, direct Y/X write, invisible sprites and reset cache OK");
}
int main(void){
 ctx.vram=vram;ctx.oam=oam;
 ppu_init(&reference);
 for(unsigned i=0;i<sizeof vram;i++)vram[i]=next();
 for(unsigned i=0;i<32;i++){reference.bg_rgb[i]=next();reference.obj_rgb[i]=next();}
 directed();
 for(unsigned i=0;i<sizeof vram;i++)vram[i]=next();
 for(unsigned t=0;t<20000;t++){
  reference.cgb_mode=true;reference.ly=t%144;
  reference.lcdc=next();reference.wx=next();reference.wy=next();reference.scx=next();reference.scy=next();
  reference.window_line=next()%144;reference.window_triggered=next()&1;
  for(unsigned i=0;i<sizeof oam;i++)oam[i]=next();
  for(unsigned i=0;i<32;i++){unsigned at=next()&16383;vram[at]=next();}
  fast=reference;
  compare_line();
 }
 puts("20,000 CGB scanlines: original pixel path and tile spans identical");
 for(unsigned t=0;t<20000;t++){
  reference.cgb_mode=false;reference.ly=t%144;
  reference.lcdc=next();reference.wx=next();reference.wy=next();reference.scx=next();reference.scy=next();
  reference.bgp=next();reference.obp0=next();reference.obp1=next();
  reference.window_line=next()%144;reference.window_triggered=next()&1;
  for(unsigned i=0;i<sizeof oam;i++)oam[i]=next();
  for(unsigned i=0;i<32;i++){unsigned at=next()&8191;vram[at]=next();}
  fast=reference;compare_line();
 }
 puts("20,000 DMG scanlines: original tile loop and new spans identical");
 for(unsigned model=0;model<2;model++){
  ppu_init(&reference);ppu_init(&fast);reference.cgb_mode=fast.cgb_mode=model;
  ctx.ppu=&fast;ctx.model=model?GB_MODEL_CGB:GB_MODEL_DMG;
  for(unsigned frame=0;frame<100;frame++)for(unsigned y=0;y<144;y++){
   reference.ly=fast.ly=y;reference.lcdc=fast.lcdc=0x93|((frame&1)?4:0);
   if(y==0||((next()&15)==0))for(unsigned n=0;n<12;n++)gb_write8(&ctx,0xfe00+(next()%160),next());
   if((next()&31)==0)reference.lcdc=fast.lcdc^=4;
   compare_line();
  }
 }
 puts("28,800 sequential lines: midframe OAM writes and size changes identical");
 dma_cache();
}
