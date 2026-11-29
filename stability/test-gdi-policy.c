#include "gdi-policy.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 for(unsigned bits=1;bits<=32;++bits)for(unsigned source=8;source<=32;source+=24){
  assert(!gdi_should_cache(GDI_DIRECT,source,bits));
  assert(gdi_should_cache(GDI_CACHED,source,bits)==(bits>=15));
  assert(gdi_should_cache(GDI_AUTO,source,bits)==(source==32&&bits>=15&&bits<=16));
 }
 puts("192 GDI policy checks passed (8/32-bit source, 1-32-bit destination)");
 return 0;
}
