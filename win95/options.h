#ifndef SML_OPTIONS_H
#define SML_OPTIONS_H
#include <stdint.h>
#include <stdbool.h>
#include "game.h"
typedef struct { unsigned width,height; bool muted,light,stretch; } GameOptions;
/* Eight bytes; explicit endian, version and flags. Invalid data leaves defaults. */
static inline bool options_decode(GameOptions *o,const uint8_t *p,unsigned n){
 if(n!=8||p[0]!='S'||p[1]!='M'||p[2]!=1||(p[3]&~7u))return false;
 unsigned w=p[4]|(unsigned)p[5]<<8,h=p[6]|(unsigned)p[7]<<8;
 if(w<160||w>4096||h<144||h>4096)return false;
 *o=(GameOptions){w,h,(p[3]&1)!=0,(p[3]&2)!=0,(p[3]&4)!=0};return true;
}
static inline void options_encode(uint8_t *p,GameOptions o){
 unsigned w=o.width<160?160:o.width>4096?4096:o.width;
 unsigned h=o.height<144?144:o.height>4096?4096:o.height;
 p[0]='S';p[1]='M';p[2]=1;p[3]=(o.muted?1:0)|(o.light?2:0)|(o.stretch?4:0);
 p[4]=(uint8_t)w;p[5]=(uint8_t)(w>>8);p[6]=(uint8_t)h;p[7]=(uint8_t)(h>>8);
}
static inline uint8_t pad_from_joystick(uint32_t x,uint32_t y,uint32_t b,uint32_t pov){
 uint8_t p=0;
 if(b&1)p|=PAD_A;
 if(b&2)p|=PAD_B;
 if(b&4)p|=PAD_SELECT;
 if(b&8)p|=PAD_START;
 if(pov<36000){
  if(pov>=31500||pov<=4500)p|=PAD_UP;
  if(pov>=4500&&pov<=13500)p|=PAD_RIGHT;
  if(pov>=13500&&pov<=22500)p|=PAD_DOWN;
  if(pov>=22500&&pov<=31500)p|=PAD_LEFT;
 }else{
  if(x<16384)p|=PAD_LEFT;else if(x>49151)p|=PAD_RIGHT;
  if(y<16384)p|=PAD_UP;else if(y>49151)p|=PAD_DOWN;
 }
 return p;
}
#endif
