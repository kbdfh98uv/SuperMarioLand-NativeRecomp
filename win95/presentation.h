#ifndef SML_PRESENTATION_H
#define SML_PRESENTATION_H
#include <stdint.h>
typedef struct { int x,y,w,h; } Viewport;
static Viewport viewport_for(int w,int h,bool stretch){
 if(w<=0||h<=0)return (Viewport){0,0,0,0};
 if(stretch)return (Viewport){0,0,w,h};
 int gw=w,gh=h;
 if((int64_t)w*9>(int64_t)h*10)gw=(h/9)*10+(h%9)*10/9;
 else gh=(w/10)*9+(w%10)*9/10;
 if(gw<1)gw=1;
 if(gh<1)gh=1;
 return (Viewport){(w-gw)/2,(h-gh)/2,gw,gh};
}
/* Cap the viewport, not the window. */
static inline Viewport viewport_capped(int w,int h,bool stretch,bool cap){
 if(!cap||w<=0||h<=0)return viewport_for(w,h,stretch);
 int cw=w>320?320:w,ch=h>288?288:h;
 Viewport v=viewport_for(cw,ch,stretch);
 v.x+=(w-cw)/2;v.y+=(h-ch)/2;
 return v;
}
/* Intersection in client coordinates. An empty rectangle has both dimensions 0. */
static inline Viewport viewport_intersection(Viewport a,Viewport b){
 int l=a.x>b.x?a.x:b.x,t=a.y>b.y?a.y:b.y;
 int r=a.x+a.w<b.x+b.w?a.x+a.w:b.x+b.w;
 int d=a.y+a.h<b.y+b.h?a.y+a.h:b.y+b.h;
 if(r<=l||d<=t)return (Viewport){0,0,0,0};
 return (Viewport){l,t,r-l,d-t};
}
#endif
