#include "gbrt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t (*const ref_read)(GBContext*,uint16_t)=gb_read8;
static void (*const ref_write)(GBContext*,uint16_t,uint8_t)=gb_write8;
static void (*const ref_alu[])(GBContext*,uint8_t)={gb_add8,gb_adc8,gb_sub8,gb_sbc8,gb_and8,gb_or8,gb_xor8,gb_cp8};
static uint8_t (*const ref_unary[])(GBContext*,uint8_t)={gb_inc8,gb_dec8};
static void (*const ref_add16)(GBContext*,uint16_t)=gb_add16;
static void (*const ref_sp[])(GBContext*,int8_t)={gb_add_sp,gb_ld_hl_sp_n};
#define SML_INLINE_ALU
#define SML_INLINE_MEMORY
#include "inline-helpers.h"
static void (*const inline_alu[])(GBContext*,uint8_t)={gb_add8,gb_adc8,gb_sub8,gb_sbc8,gb_and8,gb_or8,gb_xor8,gb_cp8};
static uint8_t (*const inline_unary[])(GBContext*,uint8_t)={gb_inc8,gb_dec8};
static void (*const inline_sp[])(GBContext*,int8_t)={gb_add_sp,gb_ld_hl_sp_n};
static GBContext a,b;
static uint8_t aw[32768],bw[32768],ah[127],bh[127],ai[129],bi[129];
static uint32_t seed=1234567;
static uint32_t next(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
int main(void){
 for(unsigned carry=0;carry<2;carry++)for(unsigned x=0;x<256;x++)for(unsigned y=0;y<256;y++){
  for(unsigned op=0;op<8;op++){
   memset(&a,0,sizeof a);a.a=x;a.f_c=carry;a.f_z=a.f_h=a.f_n=1;b=a;
   ref_alu[op](&a,y);inline_alu[op](&b,y);assert(!memcmp(&a,&b,sizeof a));
  }
  if(y==0)for(unsigned op=0;op<2;op++){
   memset(&a,0,sizeof a);a.f_c=carry;b=a;
   assert(ref_unary[op](&a,x)==inline_unary[op](&b,x));assert(!memcmp(&a,&b,sizeof a));
  }
 }
 for(unsigned i=0;i<65536;i++){
  memset(&a,0,sizeof a);a.hl=next();a.sp=next();a.f_c=next()&1;a.f_z=next()&1;b=a;uint16_t val=next();
  ref_add16(&a,val);gb_add16(&b,val);assert(!memcmp(&a,&b,sizeof a));
  for(unsigned op=0;op<2;op++){
   int8_t off=next();ref_sp[op](&a,off);inline_sp[op](&b,off);assert(!memcmp(&a,&b,sizeof a));
  }
 }
 memset(&a,0,sizeof a);memset(&b,0,sizeof b);
 a.wram=aw;b.wram=bw;a.hram=ah;b.hram=bh;a.io=ai;b.io=bi;a.wram_bank=b.wram_bank=1;
 for(unsigned i=0;i<sizeof aw;i++)aw[i]=bw[i]=next();for(unsigned i=0;i<sizeof ah;i++)ah[i]=bh[i]=next();
 unsigned count=0;
 for(unsigned dma=0;dma<2;dma++){
  a.dma.active=b.dma.active=dma;
  for(unsigned addr=0xc000;addr<=0xffff;addr++){
   if(!(addr<0xe000||addr>=0xff80||addr==0xff7f))continue;
   assert(ref_read(&a,addr)==gb_read8(&b,addr));uint8_t val=next();ref_write(&a,addr,val);gb_write8(&b,addr,val);
   assert(ref_read(&a,addr)==gb_read8(&b,addr));++count;
  }
  assert(!memcmp(aw,bw,sizeof aw)&&!memcmp(ah,bh,sizeof ah)&&!memcmp(ai,bi,sizeof ai));
 }
 printf("ALU 1048576 exhaustive binary cases, 1024 unary, 196608 16-bit/offset cases; %u DMA/address read-write cases OK\n",count);
 return 0;
}
