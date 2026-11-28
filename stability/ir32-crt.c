/* Benchmark-only linkage of the actual project memory primitives.
 * --wrap redirects external references in the executable, not glibc internals.
 * Keep this object native when the engine uses LTO, just like Win32. */
#include "crt-memory.h"
void *__wrap_memcpy(void*d,const void*s,size_t n){return sml_copy(d,s,n);}
void *__wrap_memset(void*d,int c,size_t n){return sml_fill(d,c,n);}
int __wrap_memcmp(const void*d,const void*s,size_t n){return sml_compare(d,s,n);}
