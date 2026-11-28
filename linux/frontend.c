#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
#ifndef SML_NO_AUDIO
#include <alsa/asoundlib.h>
#endif
#include <sys/file.h>
#include <linux/joystick.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <time.h>
#include <signal.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "window_title.h"
#include "pcm.h"
#include "presentation.h"
#include "savefile.h"
#include "options.h"

static Display *display;
static Window window;
static GC gc;
static XImage *image;
static Visual *visual;
static int depth, width=320,height=288;
static bool stretch,light,paused,muted,stats,hidden,dirty=true,focused,gamepad=true,full;
static int windowed_width=320,windowed_height=288;
static uint8_t keys;
static bool held[256];
static volatile sig_atomic_t stop;
#ifndef SML_NO_AUDIO
static snd_pcm_t *pcm;
static int64_t remainder;
#endif

static int64_t now(void){
 struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
 return (int64_t)t.tv_sec*1000000+t.tv_nsec/1000;
}
static void on_signal(int sig){(void)sig;stop=1;}
#define OPTIONS_NAME SML_WINDOW_TITLE ".cfg"
static void options_load(int screen){
 uint8_t p[8];GameOptions o;
 FILE *f=fopen(OPTIONS_NAME,"rb");
 if(!f)return;
 bool ok=fread(p,1,sizeof p,f)==sizeof p&&fgetc(f)==EOF;
 fclose(f);
 if(ok&&options_decode(&o,p,sizeof p)){
  width=o.width;height=o.height;muted=o.muted;light=o.light;stretch=o.stretch;
  if(width>DisplayWidth(display,screen)-48)width=320;
  if(height>DisplayHeight(display,screen)-96)height=288;
 }
 windowed_width=width;windowed_height=height;
}
static void options_store(void){
 uint8_t p[8];
 options_encode(p,(GameOptions){windowed_width,windowed_height,muted,light,stretch});
 int fd=open(OPTIONS_NAME ".tmp",O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
 if(fd<0)return;
 bool ok=write(fd,p,sizeof p)==sizeof p&&fsync(fd)==0;
 if(close(fd))ok=false;
 if(ok&&rename(OPTIONS_NAME ".tmp",OPTIONS_NAME)==0)return;
 unlink(OPTIONS_NAME ".tmp");
}
static int joy=-1;
static int64_t retry_joy;
static int16_t axes[8];
static bool pad_buttons[32];
static void close_joy(void){
 if(joy>=0)close(joy);
 joy=-1;memset(axes,0,sizeof axes);memset(pad_buttons,0,sizeof pad_buttons);
}
static uint8_t joystick(int64_t t){
 if(!gamepad)return 0;
 if(joy<0){
  if(t<retry_joy)return 0;
  retry_joy=t+1000000;
  const char *chosen=getenv("SML_JOYSTICK");
  if(chosen&&*chosen)joy=open(chosen,O_RDONLY|O_NONBLOCK);
  else for(int i=0;i<4&&joy<0;i++){
   char path[32];snprintf(path,sizeof path,"/dev/input/js%d",i);
   joy=open(path,O_RDONLY|O_NONBLOCK);
  }
  if(joy<0)return 0;
 }
 for(int i=0;i<128;i++){
  struct js_event e;ssize_t n=read(joy,&e,sizeof e);
  if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK))break;
  if(n<0&&errno==EINTR)continue;
  if(n!=sizeof e){close_joy();return 0;}
  unsigned type=e.type&~JS_EVENT_INIT;
  if(type==JS_EVENT_AXIS&&e.number<8)axes[e.number]=e.value;
  if(type==JS_EVENT_BUTTON&&e.number<32)pad_buttons[e.number]=e.value!=0;
 }
 if(!focused)return 0;
 uint8_t p=0;
 if(axes[0]<-16384||axes[6]<-16384)p|=PAD_LEFT;
 if(axes[0]>16384||axes[6]>16384)p|=PAD_RIGHT;
 if(axes[1]<-16384||axes[7]<-16384)p|=PAD_UP;
 if(axes[1]>16384||axes[7]>16384)p|=PAD_DOWN;
 if(pad_buttons[0])p|=PAD_A;
 if(pad_buttons[1])p|=PAD_B;
 if(pad_buttons[2]||pad_buttons[6])p|=PAD_SELECT;
 if(pad_buttons[3]||pad_buttons[7])p|=PAD_START;
 return p;
}
#ifndef SML_NO_AUDIO
static void audio_reset(void){if(pcm){snd_pcm_drop(pcm);snd_pcm_prepare(pcm);}remainder=0;}
static void audio_open(void){
 if(muted||pcm)return;
 if(snd_pcm_open(&pcm,"default",SND_PCM_STREAM_PLAYBACK,SND_PCM_NONBLOCK)<0){pcm=NULL;return;}
 if(snd_pcm_set_params(pcm,SND_PCM_FORMAT_S16_LE,SND_PCM_ACCESS_RW_INTERLEAVED,2,AUDIO_SAMPLE_RATE,1,80000)<0){
  snd_pcm_close(pcm);pcm=NULL;
 }
}
static bool audio_output(void){return !muted&&pcm!=NULL;}
static void audio_frame(const FrameClock *clock,const int16_t *samples){
 if(!audio_output())return;
 int16_t output[PCM_CAPACITY*2];snd_pcm_sframes_t delay=0;
 int correction=0;
 if(snd_pcm_delay(pcm,&delay)>=0){if(delay>1600)correction=-1;else if(delay<400)correction=1;}
 unsigned n=pcm_prepare(output,samples,clock,&remainder,correction);
 if(!n)return;
 snd_pcm_sframes_t written=snd_pcm_writei(pcm,output,n);
 if(written<0&&written!=-EAGAIN)snd_pcm_recover(pcm,(int)written,1);
 /* Never block the guest clock waiting on an overloaded audio device. */
}
static void audio_close(void){if(pcm){snd_pcm_drop(pcm);snd_pcm_close(pcm);pcm=NULL;}}
#else
static bool audio_output(void){return false;}
static void audio_open(void){}
static void audio_reset(void){}
static void audio_close(void){}
static void audio_frame(const FrameClock *clock,const int16_t *samples){(void)clock;(void)samples;}
#endif
static unsigned long channel(unsigned c,unsigned long mask){
 if(!mask)return 0;
 unsigned shift=0;while(!(mask&1)){mask>>=1;shift++;}
 return ((c*mask+127)/255)<<shift;
}
static unsigned long pixel(unsigned rgb){
 return channel((rgb>>16)&255,visual->red_mask)|channel((rgb>>8)&255,visual->green_mask)|channel(rgb&255,visual->blue_mask);
}
static void render(void){
 Viewport v=viewport_for(width,height,stretch);
 if(v.w<=0||v.h<=0||v.w>8192||v.h>8192)return;
 if(!image||image->width!=v.w||image->height!=v.h){
  if(image){XDestroyImage(image);image=NULL;}
  image=XCreateImage(display,visual,depth,ZPixmap,0,NULL,v.w,v.h,32,0);
  if(!image)return;
  image->data=calloc((size_t)image->bytes_per_line,v.h);
  if(!image->data){XDestroyImage(image);image=NULL;return;}
  XClearWindow(display,window);
 }
 #ifdef SML_MONO
 unsigned long palette[4];
 for(int i=0;i<4;i++)palette[i]=pixel(dmg_palette[i]);
#endif
 unsigned long row[GAME_WIDTH];
 int last_y=-1;
 const uint16_t endian=1;
 bool fast=image->bits_per_pixel==32&&image->byte_order==(*(const uint8_t*)&endian?LSBFirst:MSBFirst);
 for(int y=0;y<v.h;y++){
  int sy=y*GAME_HEIGHT/v.h;
  if(sy==last_y){
   memcpy(image->data+(size_t)y*image->bytes_per_line,
          image->data+(size_t)(y-1)*image->bytes_per_line,image->bytes_per_line);
   continue;
  }
  {
   for(int x=0;x<GAME_WIDTH;x++){
#ifdef SML_MONO
    row[x]=palette[game_shades[sy*GAME_WIDTH+x]&3];
#else
    row[x]=pixel(game_rgb[sy*GAME_WIDTH+x]);
#endif
   }
   last_y=sy;
  }
  if(fast){
   uint32_t *dst=(uint32_t *)(image->data+(size_t)y*image->bytes_per_line);
   for(int x=0;x<v.w;x++)dst[x]=(uint32_t)row[x*GAME_WIDTH/v.w];
  }else for(int x=0;x<v.w;x++)XPutPixel(image,x,y,row[x*GAME_WIDTH/v.w]);
 }
 XPutImage(display,window,gc,image,0,0,v.x,v.y,v.w,v.h);XFlush(display);dirty=false;
}
static uint8_t key(KeySym k){
 switch(k){case XK_Left:return PAD_LEFT;case XK_Right:return PAD_RIGHT;
 case XK_Up:return PAD_UP;case XK_Down:return PAD_DOWN;
 case XK_x:case XK_X:return PAD_A;case XK_z:case XK_Z:return PAD_B;
 case XK_Return:return PAD_START;case XK_Shift_L:case XK_Shift_R:return PAD_SELECT;
 default:return 0;}
}
static void fullscreen(void){
 Atom state=XInternAtom(display,"_NET_WM_STATE",False),full=XInternAtom(display,"_NET_WM_STATE_FULLSCREEN",False);
 XEvent e={0};e.xclient.type=ClientMessage;e.xclient.window=window;e.xclient.message_type=state;
 e.xclient.format=32;e.xclient.data.l[0]=2;e.xclient.data.l[1]=(long)full;e.xclient.data.l[3]=1;
 XSendEvent(display,DefaultRootWindow(display),False,SubstructureRedirectMask|SubstructureNotifyMask,&e);
}
#if !defined(SML_MONO)||defined(SML2)
#if defined(SML2)&&defined(SML_MONO)
#define SAVE_NAME "sml2.sav"
#elif defined(SML2)
#define SAVE_NAME "sml2dx.sav"
#else
#define SAVE_NAME "smldx.sav"
#endif
static const char *paths[]={SAVE_NAME,SAVE_NAME ".bak",SAVE_NAME ".tmp"};
static uint8_t data[GAME_SAVE_SIZE],saved[GAME_SAVE_SIZE];
static bool repair;
static int lock_fd=-1;
static SaveStatus status(SaveSlot slot){
 struct stat st;
 if(stat(paths[slot],&st)<0)return errno==ENOENT?SAVE_ABSENT:SAVE_ERROR;
 return S_ISREG(st.st_mode)&&st.st_size==sizeof data?SAVE_VALID:SAVE_INVALID;
}
static bool read_save(SaveSlot slot){
 if(status(slot)!=SAVE_VALID)return false;
 FILE *f=fopen(paths[slot],"rb");if(!f)return false;
 bool ok=fread(data,1,sizeof data,f)==sizeof data&&fgetc(f)==EOF;
 if(fclose(f))ok=false;
 return ok;
}
static bool write_temp(void){
 int fd=open(paths[SAVE_TEMP],O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
 if(fd<0)return false;
 size_t n=0;while(n<sizeof data){
  ssize_t w=write(fd,data+n,sizeof data-n);
  if(w<0&&errno==EINTR)continue;
  if(w<=0)break;
  n+=(size_t)w;
 }
 bool ok=n==sizeof data&&fsync(fd)==0;
 if(close(fd))ok=false;
 if(!ok)unlink(paths[SAVE_TEMP]);
 return ok;
}
static bool remove_save(SaveSlot slot){return unlink(paths[slot])==0;}
static bool move_save(SaveSlot from,SaveSlot to){return rename(paths[from],paths[to])==0;}
static const SaveOps ops={status,write_temp,remove_save,move_save};
static bool open_save(void){
 lock_fd=open(SAVE_NAME ".lock",O_RDWR|O_CREAT|O_NOFOLLOW,0600);
 if(lock_fd<0||flock(lock_fd,LOCK_EX|LOCK_NB)<0)return false;
 bool ok=read_save(SAVE_MAIN);
 if(!ok){ok=read_save(SAVE_BACKUP);repair=ok;}
 if(ok){game_import_save(data);memcpy(saved,data,sizeof data);}
 return true;
}
static bool store(void){
 game_export_save(data);
#ifndef SML2
 if(data[0x405]!=0x77&&!repair)return true;
#endif
 if(!repair&&!memcmp(data,saved,sizeof data))return true;
 if(!save_commit(&ops))return false;
 memcpy(saved,data,sizeof data);repair=false;
 int fd=open(".",O_RDONLY|O_DIRECTORY);if(fd>=0){fsync(fd);close(fd);}
 return true;
}
static void close_save(void){if(lock_fd>=0)close(lock_fd);}
#else
static bool open_save(void){return true;}
static bool store(void){return true;}
static void close_save(void){}
#endif
static bool local_directory(void){
 char path[4096];ssize_t n=readlink("/proc/self/exe",path,sizeof path-1);
 if(n<=0||n>=sizeof path-1)return false;
 path[n]=0;char *slash=strrchr(path,'/');if(!slash)return false;
 slash[1]=0;return chdir(path)==0;
}
int main(int argc,char **argv){
 unsigned limit=0,frames=0,drawn=0,count=0,draw_count=0;
 bool force_mute=false;
 for(int i=1;i<argc;i++){
  if(!strcmp(argv[i],"--mute"))force_mute=true;
  else if(!strcmp(argv[i],"--frames")&&i+1<argc){
   char *end;unsigned long n=strtoul(argv[++i],&end,10);
   if(*end||!n||n>1000000)return 2;
   limit=(unsigned)n;
  }else{fprintf(stderr,"Usage: %s [--mute] [--frames N]\n",argv[0]);return 2;}
 }
 if(!local_directory()){perror("Game directory");return 1;}
 display=XOpenDisplay(NULL);if(!display){fputs("Cannot open X11 display (XWayland is supported).\n",stderr);return 1;}
 int screen=DefaultScreen(display);visual=DefaultVisual(display,screen);depth=DefaultDepth(display,screen);
 if(visual->class!=TrueColor){fputs("TrueColor X11 display required.\n",stderr);XCloseDisplay(display);return 1;}
 options_load(screen);if(force_mute)muted=true;
 if(!open_save()){fputs("Cannot lock save file; close another instance or check folder permissions.\n",stderr);close_save();XCloseDisplay(display);return 1;}
 if(!game_start()){close_save();XCloseDisplay(display);return 1;}
 game_set_light_mode(light);
 window=XCreateSimpleWindow(display,RootWindow(display,screen),0,0,width,height,0,0,BlackPixel(display,screen));
 XStoreName(display,window,SML_WINDOW_TITLE);gc=XCreateGC(display,window,0,NULL);
 XSelectInput(display,window,ExposureMask|StructureNotifyMask|KeyPressMask|KeyReleaseMask|FocusChangeMask);
 Atom del=XInternAtom(display,"WM_DELETE_WINDOW",False);XSetWMProtocols(display,window,&del,1);
 Bool detectable=False;XkbSetDetectableAutoRepeat(display,True,&detectable);
 XMapWindow(display,window);XFlush(display);
 signal(SIGINT,on_signal);signal(SIGTERM,on_signal);
 audio_open();FrameClock clock={.frequency=1000000};configure_clock(&clock,now(),0,0,true);
 int64_t last_save=now(),last_stats=last_save;
 while(!stop&&(!limit||frames<limit)){
  while(XPending(display)){
   XEvent e;XNextEvent(display,&e);
   switch(e.type){
   case ClientMessage:if((Atom)e.xclient.data.l[0]==del)stop=1;break;
   case ConfigureNotify:width=e.xconfigure.width;height=e.xconfigure.height;if(!full){windowed_width=width;windowed_height=height;}XClearWindow(display,window);dirty=true;break;
   case Expose:dirty=true;break;
   case UnmapNotify:hidden=true;keys=0;memset(held,0,sizeof held);audio_reset();break;
   case MapNotify:hidden=false;dirty=true;configure_clock(&clock,now(),0,0,true);break;
   case FocusIn:focused=true;break;
   case FocusOut:focused=false;keys=0;memset(held,0,sizeof held);break;
   case KeyRelease:{
    if(!detectable&&XPending(display)){
     XEvent next;XPeekEvent(display,&next);
     if(next.type==KeyPress&&next.xkey.keycode==e.xkey.keycode&&next.xkey.time==e.xkey.time)break;
    }
    held[e.xkey.keycode&255]=false;
    keys=0;
    for(int i=0;i<256;i++)if(held[i])keys|=key(XkbKeycodeToKeysym(display,(KeyCode)i,0,0));
    break;
   }
   case KeyPress:{
    KeySym k=XLookupKeysym(&e.xkey,0);keys|=key(k);
    if(held[e.xkey.keycode&255])break;
    held[e.xkey.keycode&255]=true;
    if(k==XK_p||k==XK_Escape){paused=!paused;audio_reset();configure_clock(&clock,now(),0,0,true);}
    else if(k==XK_F2){light=!light;game_set_light_mode(light);}
    else if(k==XK_F3){stretch=!stretch;XClearWindow(display,window);dirty=true;}
    else if(k==XK_F4){stats=!stats;last_stats=now();count=draw_count=0;XStoreName(display,window,SML_WINDOW_TITLE);}
    else if(k==XK_F5){gamepad=!gamepad;close_joy();retry_joy=0;}
    else if(k==XK_F11){full=!full;fullscreen();}
    else if(k==XK_m){muted=!muted;audio_reset();if(!muted)audio_open();}
    break;
   }}
  }
  if(stop)break;
  int64_t t=now();
  if(!paused&&!hidden&&t>=clock.deadline){
   int16_t samples[AUDIO_FRAMES_MAX*2];bool draw=game_frame(keys|joystick(t),audio_output()?samples:NULL);
   frames++;count++;if(draw){drawn++;draw_count++;dirty=true;}
   audio_frame(&clock,samples);advance_clock(&clock,t,now());
  }
  if(dirty&&!hidden)render();
  if(t-last_save>=5000000){if(!store())fputs("Save failed; will retry.\n",stderr);last_save=t;}
  if(stats&&t-last_stats>=1000000){
   char title[128];double seconds=(t-last_stats)/1000000.0;
   snprintf(title,sizeof title,"%s | FPS %.1f | Draw %.1f",SML_WINDOW_TITLE,count/seconds,draw_count/seconds);
   XStoreName(display,window,title);count=draw_count=0;last_stats=t;
  }
  if(limit&&frames>=limit)break;
  int64_t wait=clock.deadline-now();int ms=paused||hidden?100:wait>0?(int)((wait+999)/1000):0;
  struct pollfd p={ConnectionNumber(display),POLLIN,0};poll(&p,1,ms);
 }
 bool ok=store();options_store();close_joy();close_save();audio_close();
 if(image)XDestroyImage(image);
 XFreeGC(display,gc);XDestroyWindow(display,window);XCloseDisplay(display);game_stop();
 if(limit)printf("frames=%u drawn=%u\n",frames,drawn);
 if(!ok){fputs("Final save failed; previous backup retained when possible.\n",stderr);return 4;}
 return 0;
}
