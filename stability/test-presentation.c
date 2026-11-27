#include <stdbool.h>
#include <assert.h>
#include "game.h"
#include "presentation.h"
static void check(int w,int h,bool stretch,int x,int y,int gw,int gh){
 Viewport v=viewport_for(w,h,stretch);
 assert(v.x==x&&v.y==y&&v.w==gw&&v.h==gh);
}
int main(void){
 check(160,144,false,0,0,160,144);
 check(320,288,false,0,0,320,288);
 check(700,600,false,17,0,666,600);
 check(1920,1080,false,360,0,1200,1080);
 check(800,600,false,67,0,666,600);
 check(320,200,false,49,0,222,200);
 check(300,500,false,0,115,300,270);
 check(80,72,false,0,0,80,72);
 check(1,1,false,0,0,1,1);
 check(0,144,false,0,0,0,0);
 check(0,0,true,0,0,0,0);
 check(1920,1080,true,0,0,1920,1080);
 check(300,500,true,0,0,300,500);
 check(80,50,true,0,0,80,50);
 for(int w=1;w<=2048;w+=7)for(int h=1;h<=1200;h+=11){
  Viewport v=viewport_for(w,h,false);
  assert(v.w>=1&&v.h>=1&&v.x>=0&&v.y>=0&&v.x+v.w<=w&&v.y+v.h<=h);
  assert(v.w==w||v.h==h);
  int diff=v.w*9-v.h*10;assert(diff>-10&&diff<10);
  v=viewport_for(w,h,true);assert(v.x==0&&v.y==0&&v.w==w&&v.h==h);
 }
 return 0;
}
