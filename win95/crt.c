#include "windows.h"
#include "api.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
void *memcpy(void*d,const void*s,size_t n){unsigned char*a=d;const unsigned char*b=s;while(n--)*a++=*b++;return d;}
void *memset(void*d,int c,size_t n){unsigned char*a=d;while(n--)*a++=(unsigned char)c;return d;}
int memcmp(const void*d,const void*s,size_t n){const unsigned char*a=d,*b=s;while(n--){int k=*a++-*b++;if(k)return k;}return 0;}
size_t strlen(const char*s){size_t n=0;while(s[n])++n;return n;}
char *strcpy(char*d,const char*s){char*a=d;while((*a++=*s++)!='\0') {}return d;}
void *malloc(size_t n){return HeapAlloc(GetProcessHeap(),0,n?n:1);}
void *calloc(size_t n,size_t s){if(s&&n>SIZE_MAX/s)return NULL;return HeapAlloc(GetProcessHeap(),8,n*s?n*s:1);}
void free(void*p){if(p)HeapFree(GetProcessHeap(),0,p);}
char *strdup(const char*s){size_t n=strlen(s)+1;char*d=malloc(n);if(d)memcpy(d,s,n);return d;}
void exit(int n){ExitProcess((U)n);for(;;){}}
int abs(int n){return n<0?-n:n;}
/* Diagnostic trace output intentionally disabled. */
FILE *stderr;
int printf(const char*s,...){return 0;}
int fprintf(FILE*f,const char*s,...){return 0;}
FILE*fopen(const char*p,const char*m){return NULL;}
int fclose(FILE*f){return 0;}
static uint64_t udivrem(uint64_t n,uint64_t d,uint64_t*r){uint64_t q=0,t=0;if(!d)exit(1);for(int i=63;i>=0;--i){uint64_t hi=t>>63;t=(t<<1)|((n>>i)&1);if(hi||t>=d){t-=d;q|=UINT64_C(1)<<i;}}if(r)*r=t;return q;}
uint64_t __udivdi3(uint64_t n,uint64_t d){return udivrem(n,d,NULL);}
uint64_t __umoddi3(uint64_t n,uint64_t d){uint64_t r;udivrem(n,d,&r);return r;}
int64_t __divdi3(int64_t n,int64_t d){uint64_t a=n<0?-(uint64_t)n:(uint64_t)n,b=d<0?-(uint64_t)d:(uint64_t)d;uint64_t q=udivrem(a,b,NULL);return (n<0)!=(d<0)?-q:q;}
int64_t __moddi3(int64_t n,int64_t d){uint64_t a=n<0?-(uint64_t)n:(uint64_t)n,b=d<0?-(uint64_t)d:(uint64_t)d,r;udivrem(a,b,&r);return n<0?-r:r;}
time_t time(time_t*p){uint64_t ft;GetSystemTimeAsFileTime(&ft);time_t t=(time_t)((ft-UINT64_C(116444736000000000))/UINT64_C(10000000));if(p)*p=t;return t;}
