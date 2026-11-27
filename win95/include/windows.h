#include <stdint.h>
#include <stddef.h>
#define WINAPI __attribute__((stdcall))
#define IMP __declspec(dllimport)
typedef void *H; typedef unsigned U; typedef uint32_t D; typedef int32_t L;
typedef struct {L x,y;} POINT;
typedef struct {L left,top,right,bottom;} RECT;
typedef struct {H hwnd;U message;U wp;L lp;D time;POINT pt;} MSG;
typedef struct {H dc;int erase;RECT rect;int restore,update;unsigned char reserved[32];} PAINT;
typedef struct {U style;L(WINAPI *proc)(H,U,U,L);int cls,extra;H instance,icon,cursor,brush;const char *menu,*name;} WC;
typedef struct {D size;L width,height;uint16_t planes,bits;D compression,imagesize;L x,y;D used,important;D colors[4];} BMP;
typedef struct {U length,flags,show;POINT min,max;RECT normal;} PLACEMENT;
