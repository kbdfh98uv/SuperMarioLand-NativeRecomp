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
 Viewport cap=viewport_capped(640,414,false,true);
 assert(cap.x==160&&cap.y==63&&cap.w==320&&cap.h==288);
 cap=viewport_capped(640,414,true,true);
 assert(cap.x==160&&cap.y==63&&cap.w==320&&cap.h==288);
 cap=viewport_capped(160,144,false,true);
 assert(cap.x==0&&cap.y==0&&cap.w==160&&cap.h==144);
 cap=viewport_capped(640,414,false,false);
 assert(cap.w==460&&cap.h==414);
 Viewport v=viewport_for(1920,1080,false);
 Viewport l={0,0,v.x,1080},r={v.x+v.w,0,1920-v.x-v.w,1080};
 assert(!viewport_intersection(v,l).w&&!viewport_intersection(v,r).w);
 assert((1920*1080-v.w*v.h)==777600);
 Viewport expose={350,10,20,100};
 Viewport q=viewport_intersection(expose,l);
 assert(q.x==350&&q.y==10&&q.w==10&&q.h==100);
 q=viewport_intersection(expose,v);
 assert(q.x==360&&q.y==10&&q.w==10&&q.h==100);
 /* Pixel-exact partition for all sizes and arbitrary dirty rectangles. */
 for(int w=1;w<100;w+=3)for(int ht=1;ht<100;ht+=7){
  Viewport v=viewport_for(w,ht,false);
  Viewport regions[5]={v,{0,0,w,v.y},{0,v.y+v.h,w,ht-v.y-v.h},
      {0,v.y,v.x,v.h},{v.x+v.w,v.y,w-v.x-v.w,v.h}};
  for(int x=0;x<w;x+=5)for(int y=0;y<ht;y+=5){
   Viewport dirty={x,y,(w-x+1)/2,(ht-y+1)/2};int area=0;
   for(unsigned i=0;i<5;i++){Viewport k=viewport_intersection(dirty,regions[i]);area+=k.w*k.h;}
   assert(area==dirty.w*dirty.h);
  }
 }
 return 0;
}
