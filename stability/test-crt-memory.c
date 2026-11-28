#include "crt-memory.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char a[288],b[288],c[288];
static int sign(int n){return (n>0)-(n<0);}
int main(void){
 for(unsigned i=0;i<sizeof a;i++)a[i]=(i*173+17)&255;
 for(unsigned off=0;off<8;off++)for(unsigned src=0;src<8;src++)for(unsigned n=0;n<257;n++){
  memset(b,0x55,sizeof b);memset(c,0x55,sizeof c);
  assert(sml_copy(b+off,a+src,n)==b+off);
  memcpy(c+off,a+src,n);assert(!memcmp(b,c,sizeof b));
  assert(sml_compare(b+off,a+src,n)==0);
  if(n){b[off+n/2]^=0xff;assert(sign(sml_compare(b+off,a+src,n))==sign(memcmp(b+off,a+src,n)));}
  assert(sml_fill(b+off,0x1ff,n)==b+off);
  memset(c+off,0xff,n);assert(!memcmp(b,c,sizeof b));
 }
 puts("16,448 CRT length/alignment cases; canaries and comparison order OK");
}
