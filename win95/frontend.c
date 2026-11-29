#include "windows.h"
#include "api.h"
#include "game.h"
#include "pcm.h"
#include "window_title.h"
#include <string.h>
#include <stdlib.h>
#include "presentation.h"
#include "savefile.h"
#include "options.h"
#include "pacing-win.h"
#include "gdi-policy.h"
#define STYLE 0x00cf0000u /* overlapped window, resizable, minimize/maximize */
#define FULL_STYLE 0x80000000u /* borderless popup */
#define START_SCALE 2
/* Include QS_SENDMESSAGE: synchronous window requests must wake a paused/minimized game. */
#define WAIT_ALL_INPUT 0xffu
#define ID_PAUSE 100
#define ID_RESET 101
#define ID_MUTE 102
#define ID_LIGHT 103
#define ID_HELP 105
#define ID_FULLSCREEN 106
#define ID_ASPECT 107
#define ID_STRETCH 108
#define ID_STATS 109
#define ID_GAMEPAD 110
#define ID_FAST_GDI 111
#define ID_DIAG 112
#define ID_BATCH_AUDIO 113
#define ID_GDI_AUTO 114
#define ID_GDI_DIRECT 115
#define ID_GDI_CACHED 116
#define ID_SCALE_CAP 117
static H window,menu,bar; static bool paused,muted,light,mini,reset=true; static uint8_t buttons;
static bool fullscreen,stretch,transitioning,focused,stats,gamepad=true;
static D pad_retry,stats_start;static unsigned stats_frames,stats_draws;
static int pad_id=-1;
static PLACEMENT old_placement;
static int client_width=GAME_WIDTH*START_SCALE,client_height=GAME_HEIGHT*START_SCALE;
static const char title[]=SML_WINDOW_TITLE;
static bool fast_gdi=true,batch_audio=true;
static GdiMode gdi_mode=GDI_AUTO;
static unsigned display_bits;
static bool scale_cap;
static WinAdaptive adaptive={.stride=2};
static Viewport frame_viewport;
#include "diagnostic.h"
#include "gdi-cache.h"
#define OPTIONS_NAME SML_WINDOW_TITLE ".cfg"
static void options_load(void){
 H h=CreateFileA(OPTIONS_NAME,0x80000000u,1,0,3,0x80,0);
 if(h==(H)(intptr_t)-1)return;
 uint8_t p[8];D n=0;GameOptions o;
 if(GetFileSize(h,0)==sizeof p&&ReadFile(h,p,sizeof p,&n,0)&&options_decode(&o,p,n)){
  client_width=o.width;client_height=o.height;muted=o.muted;light=o.light;stretch=o.stretch;
  /* Avoid restoring a giant window on a smaller display. */
  int w=GetSystemMetrics(0),ht=GetSystemMetrics(1);
  if(client_width>w-48)client_width=GAME_WIDTH*START_SCALE;
  if(client_height>ht-96)client_height=GAME_HEIGHT*START_SCALE;
 }
 CloseHandle(h);
}
static void options_store(void){
 uint8_t p[8];D n;
 options_encode(p,(GameOptions){client_width,client_height,muted,light,stretch});
 H h=CreateFileA(OPTIONS_NAME,0x40000000u,0,0,2,0x80,0);
 if(h!=(H)(intptr_t)-1){WriteFile(h,p,sizeof p,&n,0);CloseHandle(h);}
}
typedef struct { D size,flags,x,y,z,r,u,v,buttons,number,pov,reserved1,reserved2; } JoyInfo;
static uint8_t joystick(void){
 if(!gamepad||!focused)return 0;
 D t=timeGetTime();JoyInfo j={0};j.size=sizeof j;j.flags=0xc3;j.pov=65535; /* X,Y,buttons,POV */
 if(pad_id<0){
  if((D)(t-pad_retry)<1000)return 0;
  pad_retry=t;
  for(int i=0;i<2;i++){j.pov=65535;if(!joyGetPosEx(i,&j)){pad_id=i;return pad_from_joystick(j.x,j.y,j.buttons,j.pov);}}
  return 0;
 }
 if(joyGetPosEx(pad_id,&j)){pad_id=-1;pad_retry=t;return 0;}
 return pad_from_joystick(j.x,j.y,j.buttons,j.pov);
}
static void stats_reset(void){stats_start=timeGetTime();stats_frames=stats_draws=0;if(window)SetWindowTextA(window,title);}
static char *digits(char *p,unsigned v){if(v>999)v=999;*p++='0'+v/100;*p++='0'+v/10%10;*p++='0'+v%10;return p;}
static void stats_frame(bool drawn){
 if(!stats)return;
 stats_frames++;stats_draws+=drawn;
 D t=timeGetTime(),ms=t-stats_start;if(ms<1000)return;
 char s[96],*p=s;const char *q=title;while(*q)*p++=*q++;
 q=" | FPS ";while(*q)*p++=*q++;p=digits(p,(stats_frames*1000u+ms/2)/ms);
 q=" | Draw ";while(*q)*p++=*q++;p=digits(p,(stats_draws*1000u+ms/2)/ms);*p=0;
 SetWindowTextA(window,s);stats_start=t;stats_frames=stats_draws=0;
}
#ifdef SML_MONO
static BMP bitmap={40,GAME_WIDTH,-GAME_HEIGHT,1,8,0,0,0,0,4,4,{0}};
#define FRAME_PIXELS game_shades
#else
static BMP bitmap={40,GAME_WIDTH,-GAME_HEIGHT,1,32,0,0,0,0,0,0,{0}};
#define FRAME_PIXELS game_rgb
#endif
#pragma pack(push,1)
typedef struct {uint16_t tag,channels;D rate,bytes;uint16_t align,bits,extra;} WAVEFORMAT;
#pragma pack(pop)
typedef struct {char *data;D length,recorded,user,flags,loops;H next;D reserved;} WAVEHDR;
static H audio; static WAVEHDR hdr[6];
static int16_t buffers[6][PCM_CAPACITY*4],samples[AUDIO_FRAMES_MAX*2];
static int64_t remainder; static bool priming; static unsigned lead;
static WAVEHDR *pending_audio;static unsigned pending_samples,pending_frames;
static void audio_start(void){WAVEFORMAT f={1,2,AUDIO_SAMPLE_RATE,AUDIO_SAMPLE_RATE*4,4,16,0};if(waveOutOpen(&audio,(U)-1,&f,0,0,0)){audio=0;return;}for(U i=0;i<6;i++){hdr[i].data=(char*)buffers[i];hdr[i].length=sizeof buffers[i];if(!waveOutPrepareHeader(audio,&hdr[i],sizeof hdr[i]))lead++;}if(lead>3)lead=3;}
static void audio_reset(void){if(audio)waveOutReset(audio);remainder=0;priming=false;pending_audio=0;pending_samples=pending_frames=0;}
static void audio_stop(void){if(!audio)return;audio_reset();for(U i=0;i<6;i++)if(hdr[i].flags&2)waveOutUnprepareHeader(audio,&hdr[i],sizeof hdr[i]);waveOutClose(audio);}
static void audio_frame(const FrameClock*c){
 if(!audio||muted||!lead)return;
 unsigned queued=0;WAVEHDR *h=0;
 for(U i=0;i<6;i++){if(hdr[i].flags&16)queued++;else if(!h&&(hdr[i].flags&2))h=&hdr[i];}
 if(!pending_audio){if(!h){if(diagnostic)diag_dropped++;return;}pending_audio=h;pending_samples=pending_frames=0;}
 h=pending_audio;
 unsigned group=batch_audio?2:1, target=batch_audio&&lead>2?2:lead;
 int correction=(!priming&&queued==1)?1:queued*group>=4?-1:0;
 unsigned n=pcm_prepare((int16_t*)h->data+pending_samples*2,samples,c,&remainder,correction);
 if(!n){pending_audio=0;pending_samples=pending_frames=0;return;}
 pending_samples+=n;++pending_frames;
 if(pending_frames<group)return;
 if(!queued&&!priming){if(diagnostic)diag_starved++;if(target>1)priming=waveOutPause(audio)==0;}
 h->length=pending_samples*4;pending_audio=0;pending_samples=pending_frames=0;
 if(!waveOutWrite(audio,h,sizeof *h)){
  if(diagnostic)diag_writes++;
  if(priming&&queued+1>=target){if(!waveOutRestart(audio))priming=false;else audio_reset();}
 }else{if(diagnostic)diag_dropped++;audio_reset();}
}
static void draw_viewport(H dc,Viewport v);
static void update_viewport(H h){
 RECT client;if(GetClientRect(h,&client))frame_viewport=viewport_capped(client.right,client.bottom,stretch,scale_cap);
 else frame_viewport=(Viewport){0,0,0,0};
}
static void present(void){update_viewport(window);InvalidateRect(window,0,0);UpdateWindow(window);}
static void present_frame(void){
 cached_valid=false;
 Viewport v=frame_viewport;
 if(v.w<=0||v.h<=0)return;
 /* Routine frame: avoid routing the entire blit through synchronous WM_PAINT.
    Resize, exposure and margin repair still use the normal paint path. */
 if(fast_gdi){H dc=GetDC(window);if(dc){draw_viewport(dc,v);ReleaseDC(window,dc);return;}}
 RECT damage={v.x,v.y,v.x+v.w,v.y+v.h};
 InvalidateRect(window,&damage,0);UpdateWindow(window);
}
static void check(U id,bool on){CheckMenuItem(menu,id,on?8:0);}
/* Dynamically resolved: no new mandatory DLL imports on Windows 95. */
static void native_dpi(void){
 H u=GetModuleHandleA("user32.dll");
 if(!u)return;
 typedef int (WINAPI *DpiContext)(H); typedef int (WINAPI *DpiAware)(void);
 DpiContext context=(DpiContext)GetProcAddress(u,"SetProcessDpiAwarenessContext");
 if(context && context((H)(intptr_t)-4))return;
 DpiAware aware=(DpiAware)GetProcAddress(u,"SetProcessDPIAware"); if(aware)aware();
}
static RECT outer_rect(U dpi,int width,int height){
 RECT r={0,0,width,height};
 typedef int (WINAPI *AdjustDpi)(RECT*,D,int,D,U);
 H u=GetModuleHandleA("user32.dll"); AdjustDpi fn=u?(AdjustDpi)GetProcAddress(u,"AdjustWindowRectExForDpi"):0;
 if(dpi && fn && fn(&r,STYLE,1,0,dpi))return r;
 r=(RECT){0,0,width,height};AdjustWindowRect(&r,STYLE,1);return r;
}
/* Borderless fullscreen on current monitor; Win95 falls back to primary. */
static void place_fullscreen(H h){
 typedef H (WINAPI *MonitorFrom)(H,D);
 typedef struct {D size;RECT monitor,work;D flags;} MonitorInfo;
 typedef int (WINAPI *MonitorGet)(H,MonitorInfo*);
 H u=GetModuleHandleA("user32.dll");
 MonitorFrom from=u?(MonitorFrom)GetProcAddress(u,"MonitorFromWindow"):0;
 MonitorGet get=u?(MonitorGet)GetProcAddress(u,"GetMonitorInfoA"):0;
 MonitorInfo info={0};info.size=sizeof info;
 RECT r={0,0,GetSystemMetrics(0),GetSystemMetrics(1)};
 if(from&&get&&get(from(h,2),&info))r=info.monitor;
 SetWindowPos(h,0,r.left,r.top,r.right-r.left,r.bottom-r.top,0x230);
}
static void toggle_fullscreen(void){
 if(transitioning)return;
 transitioning=true;audio_reset();buttons=0;reset=true;
 if(!fullscreen){
  old_placement.length=sizeof old_placement;
  if(GetWindowPlacement(window,&old_placement)){
   fullscreen=true;
   SetMenu(window,0);SetWindowLongA(window,-16,(L)(FULL_STYLE|0x10000000u));
   place_fullscreen(window);
  }
 }else{
  fullscreen=false;SetWindowLongA(window,-16,(L)(STYLE|0x10000000u));SetMenu(window,bar);
  SetWindowPos(window,0,0,0,0,0,0x237); /* refresh non-client style, keep size and position */
  SetWindowPlacement(window,&old_placement);
 }
 check(ID_FULLSCREEN,fullscreen);transitioning=false;present();
}
static void black_rect(H dc,Viewport dirty,int l,int t,int r,int b){
 Viewport rect=viewport_intersection(dirty,(Viewport){l,t,r-l,b-t});
 if(rect.w>0&&rect.h>0){RECT q={rect.x,rect.y,rect.x+rect.w,rect.y+rect.h};FillRect(dc,&q,GetStockObject(4));}
}
static void paint_game(H h,H dc,RECT damage){
 RECT c;if(!GetClientRect(h,&c))return;
 int w=c.right,hg=c.bottom;Viewport v=viewport_capped(w,hg,stretch,scale_cap);
 if(!v.w||!v.h)return;
 Viewport dirty={damage.left,damage.top,damage.right-damage.left,damage.bottom-damage.top};
 /* Exposure/resize may touch margins; routine frame invalidation does not. */
 black_rect(dc,dirty,0,0,w,v.y);black_rect(dc,dirty,0,v.y+v.h,w,hg);
 black_rect(dc,dirty,0,v.y,v.x,v.y+v.h);black_rect(dc,dirty,v.x+v.w,v.y,w,v.y+v.h);
 if(!FRAME_PIXELS){black_rect(dc,dirty,0,0,w,hg);return;}
 if(!viewport_intersection(dirty,v).w)return;
 draw_viewport(dc,v);
}
static void draw_viewport(H dc,Viewport v){
 if(!FRAME_PIXELS)return;
 if(!display_bits)display_bits=GetDeviceCaps(dc,12)*GetDeviceCaps(dc,14);
 if(fast_gdi&&(v.w>GAME_WIDTH||v.h>GAME_HEIGHT)){
  if(gdi_should_cache(gdi_mode,bitmap.bits,display_bits)&&gdi_cache_draw(dc,v,FRAME_PIXELS,&bitmap)){if(diagnostic)diag_cached++;return;}
 }
 if(diagnostic)diag_direct++;
 if(v.w==GAME_WIDTH&&v.h==GAME_HEIGHT)
  SetDIBitsToDevice(dc,v.x,v.y,GAME_WIDTH,GAME_HEIGHT,0,0,0,GAME_HEIGHT,FRAME_PIXELS,&bitmap,0);
 else {
  SetStretchBltMode(dc,3); /* COLORONCOLOR: nearest-neighbor, never HALFTONE */
  StretchDIBits(dc,v.x,v.y,v.w,v.h,0,0,GAME_WIDTH,GAME_HEIGHT,FRAME_PIXELS,&bitmap,0,0x00cc0020u);
 }
}
static void set_stretch(bool on){stretch=on;check(ID_ASPECT,!stretch);check(ID_STRETCH,stretch);present();}
static void set_gdi_mode(GdiMode mode){
 gdi_mode=mode;gdi_cache_release();display_bits=0;
 check(ID_GDI_AUTO,mode==GDI_AUTO);check(ID_GDI_DIRECT,mode==GDI_DIRECT);check(ID_GDI_CACHED,mode==GDI_CACHED);
 present();
}
static void command(U id){switch(id){case ID_GDI_AUTO:case ID_GDI_DIRECT:case ID_GDI_CACHED:set_gdi_mode((GdiMode)(id-ID_GDI_AUTO));break;case ID_SCALE_CAP:scale_cap=!scale_cap;check(id,scale_cap);present();break;case ID_PAUSE:paused=!paused;check(id,paused);audio_reset();break;case ID_RESET:cached_valid=false;game_start();paused=false;check(ID_PAUSE,false);audio_reset();present();break;case ID_MUTE:muted=!muted;check(id,muted);audio_reset();break;case ID_LIGHT:light=!light;game_set_light_mode(light);check(id,light);break;case ID_STATS:stats=!stats;check(id,stats);stats_reset();break;case ID_FAST_GDI:fast_gdi=!fast_gdi;gdi_cache_release();check(id,fast_gdi);present();break;case ID_BATCH_AUDIO:batch_audio=!batch_audio;audio_reset();check(id,batch_audio);break;case ID_DIAG:diag_toggle();check(id,diagnostic!=0);break;case ID_GAMEPAD:gamepad=!gamepad;check(id,gamepad);pad_id=-1;pad_retry=timeGetTime()-1000;break;case ID_FULLSCREEN:toggle_fullscreen();break;case ID_ASPECT:set_stretch(false);break;case ID_STRETCH:set_stretch(true);break;case ID_HELP:audio_reset();MessageBoxA(window,"Flechas: moverse\nX: A (saltar)\nZ: B (correr/disparar)\nEnter: Start\nMayus: Select\nP o Esc: pausa\nF2: modo ligero\nF3: original 10:9 / estirar\nF4: FPS\nF5: GDI rapido\nF6: diagnostico CSV\nF7: audio agrupado\nF8: cache GDI auto/directa/forzada\nF9: limitar imagen a 320x288\nMando: botones 1/2 A/B, 3/4 Select/Start\nF11: pantalla completa","Controles",0);break;}reset=true;}
static U key(U k){switch(k){case 0x25:return PAD_LEFT;case 0x26:return PAD_UP;case 0x27:return PAD_RIGHT;case 0x28:return PAD_DOWN;case 'X':return PAD_A;case 'Z':return PAD_B;case 13:return PAD_START;case 16:return PAD_SELECT;default:return 0;}}
static L WINAPI proc(H h,U msg,U wp,L lp){switch(msg){case 15:{PAINT p;H dc=BeginPaint(h,&p);paint_game(h,dc,p.rect);EndPaint(h,&p);return 0;}
case 0x14:return 1; /* paint_game covers the entire client area */
case 0x02e0:{if(!fullscreen&&!transitioning){RECT *suggested=(RECT*)lp;RECT r=outer_rect(wp&0xffff,client_width,client_height);SetWindowPos(h,0,suggested->left,suggested->top,r.right-r.left,r.bottom-r.top,0x14);}return 0;}
case 5:mini=wp==1;reset=true;update_viewport(h);if(mini){buttons=0;audio_reset();}else if(!fullscreen&&!transitioning){RECT c;if(GetClientRect(h,&c)){client_width=c.right;client_height=c.bottom;}}InvalidateRect(h,0,0);return 0;
case 0x100:buttons|=key(wp);if(!(lp&(1L<<30))){if(wp=='P'||wp==27)command(ID_PAUSE);else if(wp==0x70)command(ID_HELP);else if(wp==0x71)command(ID_LIGHT);else if(wp==0x72)command(stretch?ID_ASPECT:ID_STRETCH);else if(wp==0x73)command(ID_STATS);else if(wp==0x74)command(ID_FAST_GDI);else if(wp==0x75)command(ID_DIAG);else if(wp==0x76)command(ID_BATCH_AUDIO);else if(wp==0x77)command(ID_GDI_AUTO+(gdi_mode+1)%3);else if(wp==0x78)command(ID_SCALE_CAP);else if(wp==0x7a)command(ID_FULLSCREEN);}return 0;
case 0x101:buttons&=~key(wp);return 0;
case 7:focused=true;pad_retry=timeGetTime()-1000;return 0;
case 8:focused=false;buttons=0;return 0;
case 0x7e:gdi_cache_release();display_bits=0;reset=true;if(fullscreen&&!transitioning)place_fullscreen(h);update_viewport(h);InvalidateRect(h,0,0);return 0;
case 0x111:command(wp&0xffff);return 0;
case 0x211:case 0x231:audio_reset();buttons=0;break;
case 0x212:case 0x232:reset=true;break;
case 2:if(fullscreen&&bar){DestroyMenu(bar);bar=0;}PostQuitMessage(0);return 0;
}return DefWindowProcA(h,msg,wp,lp);}
static int64_t now(void){static D last;static uint64_t elapsed;D n=timeGetTime();elapsed+=(D)(n-last);last=n;return (int64_t)(elapsed*1000);}
#ifdef DX_EXTERNAL_ROM
static uint8_t dx_rom[262144];
static bool load_dx(void) {
    H f=CreateFileA("smldx.gbc",0x80000000u,1,0,3,0x80,0);
    if(f==(H)(intptr_t)-1)return false;
    D n=0; bool ok=GetFileSize(f,0)==sizeof dx_rom && ReadFile(f,dx_rom,sizeof dx_rom,&n,0) && n==sizeof dx_rom;
    CloseHandle(f); return ok && game_load_rom(dx_rom,n);
}
#endif
#if !defined(SML_MONO) || defined(SML2)
#if defined(SML2) && !defined(SML_MONO)
#define SAVE_NAME "sml2dx.sav"
#elif defined(SML2)
#define SAVE_NAME "sml2.sav"
#else
#define SAVE_NAME "smldx.sav"
#endif
static uint8_t save_data[GAME_SAVE_SIZE], saved_data[GAME_SAVE_SIZE];
static bool have_save,needs_repair;
static H save_lock;
static bool lock_save(void){save_lock=CreateFileA(SAVE_NAME ".lock",0xc0000000u,0,0,4,0x80,0);return save_lock!=(H)(intptr_t)-1;}
static void unlock_save(void){if(save_lock&&save_lock!=(H)(intptr_t)-1)CloseHandle(save_lock);}
static bool read_save(const char *name){H f=CreateFileA(name,0x80000000u,1,0,3,0x80,0);if(f==(H)(intptr_t)-1)return false;D n=0;bool ok=GetFileSize(f,0)==sizeof save_data && ReadFile(f,save_data,sizeof save_data,&n,0)&&n==sizeof save_data;CloseHandle(f);return ok;}
static void load_save(void){bool ok=read_save(SAVE_NAME);if(!ok){ok=read_save(SAVE_NAME ".bak");needs_repair=ok;}if(ok){game_import_save(save_data);memcpy(saved_data,save_data,sizeof save_data);have_save=true;}}
static const char *const save_paths[] = {SAVE_NAME, SAVE_NAME ".bak", SAVE_NAME ".tmp"};
static SaveStatus save_status(SaveSlot slot) {
 H f=CreateFileA(save_paths[slot],0x80000000u,1,0,3,0x80,0);
 if(f==(H)(intptr_t)-1) {D e=GetLastError();return e==2||e==3?SAVE_ABSENT:SAVE_ERROR;}
 D high=0,size=GetFileSize(f,&high);
 bool ok=CloseHandle(f)!=0;
 if(!ok||size==0xffffffffu)return SAVE_ERROR;
 return !high&&size==sizeof save_data?SAVE_VALID:SAVE_INVALID;
}
static bool save_remove(SaveSlot slot){return DeleteFileA(save_paths[slot])!=0;}
static bool save_move(SaveSlot from,SaveSlot to){return MoveFileA(save_paths[from],save_paths[to])!=0;}
static bool save_write_temp(void){
 H f=CreateFileA(save_paths[SAVE_TEMP],0x40000000u,0,0,2,0x80,0);
 if(f==(H)(intptr_t)-1)return false;
 D n=0;bool ok=WriteFile(f,save_data,sizeof save_data,&n,0)&&n==sizeof save_data&&FlushFileBuffers(f);
 if(!CloseHandle(f)||!ok){DeleteFileA(save_paths[SAVE_TEMP]);return false;}
 return true;
}
static const SaveOps save_ops={save_status,save_write_temp,save_remove,save_move};
static bool store_save(void){
 game_export_save(save_data);
#ifdef SML2
 /* The working SRAM also holds transient game data. Persist changed bytes. */
 if(!needs_repair&&!memcmp(save_data,saved_data,sizeof save_data))return true;
#else
 if(save_data[0x405]!=0x77)return true; if(!needs_repair&&have_save&&!memcmp(save_data,saved_data,sizeof save_data))return true;
#endif
 if(!save_commit(&save_ops))return false;
 memcpy(saved_data,save_data,sizeof save_data);have_save=true;needs_repair=false;return true;
}
#else
static void load_save(void){} static bool store_save(void){return true;}
static bool lock_save(void){return true;} static void unlock_save(void){}
#endif
/* Direct launch and selector launch must use the same local save directory. */
static bool use_exe_folder(void){
 char folder[260]; D n=GetModuleFileNameA(0,folder,sizeof folder);
 if(!n||n>=sizeof folder)return false;
 while(n&&folder[n-1]!='\\')--n;
 if(!n)return false;
 folder[n]=0;return SetCurrentDirectoryA(folder)!=0;
}
static int run(void){
 native_dpi();
 if(!use_exe_folder()){MessageBoxA(0,"No se pudo acceder a la carpeta del juego.",title,16);return 1;}
#ifdef DX_EXTERNAL_ROM
if(!load_dx()){MessageBoxA(0,"Coloca la ROM Super Mario Land DX 2.0 (smldx.gbc) en la carpeta de trabajo.",title,16);return 1;}
#endif
options_load();
if(!lock_save()){MessageBoxA(0,"No se puede abrir el guardado. Cierra otra instancia de esta edicion o revisa los permisos de la carpeta.",title,16);return 5;}
load_save();
if(!game_start()){MessageBoxA(0,"No se pudo iniciar el juego.",title,16);return 1;}
game_set_light_mode(light);
#ifdef SML_MONO
 for(U i=0;i<4;i++)bitmap.colors[i]=dmg_palette[i]&0xffffff;
#endif
 H instance=GetModuleHandleA(0);WC wc={0};wc.proc=proc;wc.instance=instance;wc.cursor=LoadCursorA(0,(const char*)32512);wc.name="MarioLand95";if(!RegisterClassA(&wc))return 2;
 bar=CreateMenu();menu=CreatePopupMenu();AppendMenuA(menu,0,ID_PAUSE,"&Pausa\tP / Esc");AppendMenuA(menu,0,ID_RESET,"&Reiniciar");AppendMenuA(menu,muted?8:0,ID_MUTE,"&Silenciar");AppendMenuA(menu,light?8:0,ID_LIGHT,"Modo &ligero adaptativo\tF2");AppendMenuA(bar,0x10,(U)menu,"&Juego");AppendMenuA(menu,0,ID_FULLSCREEN,"Pantalla &completa\tF11");AppendMenuA(menu,stretch?0:8,ID_ASPECT,"Proporcion &original 10:9\tF3");AppendMenuA(menu,stretch?8:0,ID_STRETCH,"&Estirar a todo el espacio\tF3");AppendMenuA(menu,0,ID_STATS,"&FPS\tF4");AppendMenuA(menu,8,ID_GAMEPAD,"&Mando");AppendMenuA(menu,8,ID_FAST_GDI,"GDI rapido\tF5");AppendMenuA(menu,0,ID_DIAG,"Diagnostico CSV\tF6");AppendMenuA(menu,8,ID_BATCH_AUDIO,"Audio agrupado\tF7");AppendMenuA(menu,8,ID_GDI_AUTO,"Cache GDI automatica\tF8");AppendMenuA(menu,0,ID_GDI_DIRECT,"GDI sin cache");AppendMenuA(menu,0,ID_GDI_CACHED,"Cache GDI forzada");AppendMenuA(menu,0,ID_SCALE_CAP,"Limitar imagen a 320x288\tF9");AppendMenuA(menu,0,ID_HELP,"&Controles");int initial_w=client_width,initial_h=client_height;RECT r=outer_rect(0,initial_w,initial_h);window=CreateWindowExA(0,wc.name,title,STYLE,(int)0x80000000,(int)0x80000000,r.right-r.left,r.bottom-r.top,0,bar,instance,0);if(!window)return 3;
 /* Correct non-client sizing even if a theme/DPI changed the menu metrics. */
 RECT client,wr; if(GetClientRect(window,&client)&&GetWindowRect(window,&wr))SetWindowPos(window,0,0,0,wr.right-wr.left+initial_w-client.right,wr.bottom-wr.top+initial_h-client.bottom,0x16);
 present();ShowWindow(window,1);audio_start();bool fine=timeBeginPeriod(1)==0, timer_active=true;FrameClock clock={.frequency=1000000};D last_save=timeGetTime();
 for(;;){MSG m;for(U i=0;i<32&&PeekMessageA(&m,0,0,0,1);i++){if(m.message==0x12)goto done;TranslateMessage(&m);DispatchMessageA(&m);}if(paused||mini){if(timer_active){if(fine)timeEndPeriod(1);fine=false;timer_active=false;}reset=true;if(!PeekMessageA(&m,0,0,0,0))MsgWaitForMultipleObjects(0,0,0,0xffffffff,WAIT_ALL_INPUT);continue;}if(!timer_active){fine=timeBeginPeriod(1)==0;timer_active=true;}int64_t t=now();if(reset){configure_clock(&clock,t,0,0,true);win_adaptive_reset(&adaptive);game_set_light_mode(light);if(stats)stats_reset();reset=false;}if(t>=clock.deadline){
 bool drawn=game_frame(buttons|joystick(),(!muted&&audio&&lead)?samples:NULL);
 D stamp=diagnostic?timeGetTime():0;
 if(drawn)present_frame();
 if(diagnostic){D end=timeGetTime();diag_paint+=end-stamp;stamp=end;diag_frames++;diag_draws+=drawn;}
 audio_frame(&clock);
 if(diagnostic){diag_audio+=timeGetTime()-stamp;}
 stats_frame(drawn);
 if((D)(timeGetTime()-last_save)>=5000){last_save=timeGetTime();store_save();if(diagnostic)diag_save+=timeGetTime()-last_save;}
 int64_t finished=now();if(diagnostic&&finished>clock.deadline+clock.period)diag_late++;
 win_advance_clock(&clock,t,finished);diag_report(batch_audio);
 if(light&&win_adaptive_update(&adaptive,finished-t,drawn,clock.period))game_set_draw_stride(adaptive.stride);
 }else{D delta=(D)(clock.deadline-t);D ms=(delta+999u)/1000u;D stamp=diagnostic?timeGetTime():0;MsgWaitForMultipleObjects(0,0,0,ms,WAIT_ALL_INPUT);if(diagnostic)diag_wait+=timeGetTime()-stamp;}}
 done:diag_stop();gdi_cache_release();if(fine)timeEndPeriod(1);audio_stop();bool saved=store_save();options_store();unlock_save();game_stop();if(!saved){MessageBoxA(0,"No se pudo guardar la partida. Revisa el espacio y los permisos de la carpeta. La copia anterior se conserva cuando es posible.",title,16);return 4;}return 0;}
void entry(void){exit(run());}
