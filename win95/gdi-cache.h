#ifndef SML_GDI_CACHE_H
#define SML_GDI_CACHE_H
/* A native device-dependent 160x144 bitmap lets the display driver scale a
 * surface already in its own pixel format. No extra DLL; old GDI fallback. */
static H cached_dc,cached_bitmap,cached_old;
static bool cached_valid,cached_failed;
static void gdi_cache_release(void){
 if(cached_dc&&cached_old)SelectObject(cached_dc,cached_old);
 if(cached_bitmap)DeleteObject(cached_bitmap);
 if(cached_dc)DeleteDC(cached_dc);
 cached_dc=cached_bitmap=cached_old=0;cached_valid=false;cached_failed=false;
}
static bool gdi_cache_draw(H dc,Viewport v,const void *pixels,const BMP *info){
 if(cached_failed)return false;
 if(!cached_dc){
  /* Palettized display drivers may map colors differently before scaling. */
  if(GetDeviceCaps(dc,12)*GetDeviceCaps(dc,14)<15){cached_failed=true;return false;}
  cached_dc=CreateCompatibleDC(dc);
  if(cached_dc)cached_bitmap=CreateCompatibleBitmap(dc,GAME_WIDTH,GAME_HEIGHT);
  if(cached_bitmap)cached_old=SelectObject(cached_dc,cached_bitmap);
  if(!cached_dc||!cached_bitmap||!cached_old||cached_old==(H)(intptr_t)-1){
   if(cached_old==(H)(intptr_t)-1)cached_old=0;
   gdi_cache_release();cached_failed=true;return false;
  }
 }
 if(!cached_valid){
  if(SetDIBitsToDevice(cached_dc,0,0,GAME_WIDTH,GAME_HEIGHT,0,0,0,GAME_HEIGHT,pixels,info,0)!=GAME_HEIGHT){
   gdi_cache_release();cached_failed=true;return false;
  }
  cached_valid=true;
 }
 SetStretchBltMode(dc,3);
 if(!StretchBlt(dc,v.x,v.y,v.w,v.h,cached_dc,0,0,GAME_WIDTH,GAME_HEIGHT,0x00cc0020u)){
  gdi_cache_release();cached_failed=true;return false;
 }
 return true;
}
#endif
