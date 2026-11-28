#ifndef SML_CRT_MEMORY_H
#define SML_CRT_MEMORY_H
#include <stddef.h>
#include <stdint.h>
/* x86 permits unaligned word loads. Packed may_alias expresses this without
 * violating C alignment or effective type rules; only used in the x86 CRT. */
typedef struct __attribute__((packed,may_alias)) { uint32_t v; } SmlWord;
static inline void *sml_copy(void *d,const void *s,size_t n){
 unsigned char *a=d;const unsigned char *b=s;
 while(n>=4){((SmlWord*)a)->v=((const SmlWord*)b)->v;a+=4;b+=4;n-=4;}
 while(n--)*a++=*b++;return d;
}
static inline void *sml_fill(void *d,int c,size_t n){
 unsigned char *a=d;uint32_t word=(uint32_t)(unsigned char)c*UINT32_C(0x01010101);
 while(n>=4){((SmlWord*)a)->v=word;a+=4;n-=4;}
 while(n--)*a++=(unsigned char)c;return d;
}
static inline int sml_compare(const void *d,const void *s,size_t n){
 const unsigned char *a=d,*b=s;
 while(n>=4&&((const SmlWord*)a)->v==((const SmlWord*)b)->v){a+=4;b+=4;n-=4;}
 while(n--){int k=*a++-*b++;if(k)return k;}return 0;
}
#endif
