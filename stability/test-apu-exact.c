#include "minigb_apu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
extern void reference_callback(struct minigb_apu_ctx*,audio_sample_t*);
static uint32_t seed=1;
static unsigned next(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
static void set(struct minigb_apu_ctx *a,unsigned addr,unsigned v){minigb_apu_audio_write(a,addr,v);}
static void setup(struct minigb_apu_ctx *a){
 memset(a,0,sizeof *a);minigb_apu_audio_init(a);set(a,0xff26,0x80);set(a,0xff24,0x77);set(a,0xff25,0xff);
 for(int i=0;i<16;i++)set(a,0xff30+i,next());
 set(a,0xff10,0x11);set(a,0xff11,0x80);set(a,0xff12,0xf1);set(a,0xff13,0x60);set(a,0xff14,0x83);
 set(a,0xff16,0x40);set(a,0xff17,0x98);set(a,0xff18,0x50);set(a,0xff19,0x83);
 set(a,0xff1a,0x80);set(a,0xff1c,0x20);set(a,0xff1d,0x60);set(a,0xff1e,0x83);
 set(a,0xff20,0);set(a,0xff21,0xc8);set(a,0xff22,0x43);set(a,0xff23,0x80);
}
int main(void){
 struct minigb_apu_ctx a,b;audio_sample_t x[AUDIO_SAMPLES_TOTAL],y[AUDIO_SAMPLES_TOTAL];setup(&a);b=a;
 for(unsigned i=0;i<50000;i++){
  if(i%3==0){unsigned addr=0xff10+next()%0x30,v=next()&255;set(&a,addr,v);set(&b,addr,v);}
  if(i%100==0){setup(&a);b=a;}
  reference_callback(&a,i%7?x:NULL);minigb_apu_audio_callback(&b,i%7?y:NULL);
  assert(!memcmp(&a,&b,sizeof a));if(i%7)assert(!memcmp(x,y,sizeof x));
 }
 puts("50000 APU frames: exact samples and state");
 for(int repeat=0;repeat<9;repeat++){
  setup(&a);double seconds[2];
  for(int mode=repeat&1,k=0;k<2;k++,mode^=1){
   struct minigb_apu_ctx z=a;clock_t start=clock();
   for(unsigned i=0;i<30000;i++){
    if(i%100==0){set(&z,0xff14,0x83);set(&z,0xff19,0x83);set(&z,0xff1e,0x83);set(&z,0xff23,0x80);}
    if(mode)minigb_apu_audio_callback(&z,x);else reference_callback(&z,x);
   }
   seconds[mode]=(double)(clock()-start)/CLOCKS_PER_SEC;
  }
  printf("audio %d %.6f %.6f\n",repeat,seconds[0],seconds[1]);
 }
}
