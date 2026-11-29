#include "pcm.h"
#include "pacing-win.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
extern unsigned reference_pcm(int16_t*,const int16_t*,const FrameClock*,int64_t*,int);
static uint32_t seed=1;
static uint32_t next(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
int main(void){
 int16_t src[AUDIO_FRAMES_MAX*2],a[PCM_CAPACITY*2],b[PCM_CAPACITY*2];
 for(unsigned i=0;i<AUDIO_FRAMES_MAX*2;i++)src[i]=(int16_t)next();
 const int64_t freqs[]={1000000,1000000000,10000000};
 for(unsigned j=0;j<3;j++){
  FrameClock c={.frequency=freqs[j]};configure_clock(&c,0,0,0,true);int64_t r=0,s=0;
  for(unsigned i=0;i<20000;i++){
   int correction=(int)(next()%3)-1;
   unsigned na=reference_pcm(a,src,&c,&r,correction),nb=pcm_prepare(b,src,&c,&s,correction);
   assert(na==nb&&r==s&&!memcmp(a,b,na*4));
  }
 }
 puts("60000 PCM periods: exact output and fractional remainder");
 FrameClock original={.frequency=1000000};configure_clock(&original,0,0,0,true);FrameClock fast=original;
 int64_t fast_finish=0;
 for(unsigned i=0;i<600;i++){
  int64_t start=original.deadline;advance_clock(&original,start,start+18000);
  start=fast_finish>fast.deadline?fast_finish:fast.deadline;fast_finish=start+18000;win_advance_clock(&fast,start,fast_finish);
 }
 printf("18ms work: original %.2f FPS, rebased %.2f FPS (simulated deadlines)\n",600000000.0/original.deadline,600000000.0/fast_finish);
 assert(fast_finish==10800000&&original.deadline>fast_finish);
 for(unsigned i=0;i<100000;i++){
  int64_t prior=fast.deadline,start=prior+(next()%60000),finish=start+next()%80000;
  win_advance_clock(&fast,start,finish);
  assert(fast.deadline>=finish-fast.period&&fast.deadline>=prior+fast.period);
 }
 puts("100000 deadline cases: at most one period of debt");
 FrameClock sim={.frequency=1000000};configure_clock(&sim,0,0,0,true);
 int64_t end=0;
 for(unsigned i=0;i<600;i++){
  int64_t start=end>sim.deadline?end:sim.deadline;
  end=start+(i%3==0?30000:9000);
  win_advance_clock(&sim,start,end);
 }
 assert(end>9900000&&end<10100000);
 WinAdaptive a;win_adaptive_reset(&a);
 for(unsigned i=0;i<240;i++){bool draw=i%a.stride==0;win_adaptive_update(&a,draw?30000:9000,draw,sim.period);}
 assert(a.stride==3);
 for(unsigned i=0;i<240;i++){bool draw=i%a.stride==0;win_adaptive_update(&a,draw?50000:9000,draw,sim.period);}
 assert(a.stride==4);
 for(unsigned i=0;i<240;i++){bool draw=i%a.stride==0;win_adaptive_update(&a,draw?10000:5000,draw,sim.period);}
 assert(a.stride==2);
 puts("Adaptive alternating workload: native cadence, 2/3/4 stride and recovery");
}
