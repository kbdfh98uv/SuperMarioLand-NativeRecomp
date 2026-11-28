#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>

static const char *names[]={"SuperMarioLand","SuperMarioLandDX","SuperMarioLand2","SuperMarioLand2DX"};
static const char *labels[]={"Super Mario Land","Super Mario Land DX","Super Mario Land 2","Super Mario Land 2 DX"};
static int selected=-1;
static bool ready(int i){return access(names[i],X_OK)==0;}
static bool local_directory(void){
 char path[4096];ssize_t n=readlink("/proc/self/exe",path,sizeof path-1);
 if(n<=0||n>=(ssize_t)sizeof path-1)return false;
 path[n]=0;char *slash=strrchr(path,'/');if(!slash)return false;
 slash[1]=0;return chdir(path)==0;
}
static void paint(Display *d,Window w,GC gc,int width,int height){
 int screen=DefaultScreen(d);
 unsigned long black=BlackPixel(d,screen),white=WhitePixel(d,screen);
 XSetForeground(d,gc,white);XFillRectangle(d,w,gc,0,0,width,height);
 XSetForeground(d,gc,black);
 const char *title="SUPER MARIO LAND  /  NATIVE COLLECTION";
 XDrawString(d,w,gc,16,25,title,strlen(title));
 int cw=(width-48)/2,ch=(height-76)/2;
 if(cw<1||ch<1)return;
 for(int i=0;i<4;i++){
  int x=16+(i%2)*(cw+16),y=42+(i/2)*(ch+12);
  XSetForeground(d,gc,black);
  if(i==selected){XFillRectangle(d,w,gc,x,y,cw,ch);XSetForeground(d,gc,white);}
  else XDrawRectangle(d,w,gc,x,y,cw,ch);
  XDrawString(d,w,gc,x+8,y+20,labels[i],strlen(labels[i]));
  const char *state=ready(i)?"Disponible":"Sin compilar";
  XDrawString(d,w,gc,x+8,y+38,state,strlen(state));
 }
 XFlush(d);
}
static void advance(int step){
 for(int n=0;n<4;n++){selected=(selected+step+4)%4;if(ready(selected))return;}
 selected=-1;
}
int main(void){
 if(!local_directory())return 1;
 Display *d=XOpenDisplay(NULL);if(!d){fputs("X11 display required.\n",stderr);return 1;}
 int s=DefaultScreen(d),width=480,height=200;
 Window w=XCreateSimpleWindow(d,RootWindow(d,s),0,0,width,height,0,BlackPixel(d,s),WhitePixel(d,s));
 XStoreName(d,w,"Super Mario Land Native Collection");
 Atom del=XInternAtom(d,"WM_DELETE_WINDOW",False);XSetWMProtocols(d,w,&del,1);
 XSelectInput(d,w,ExposureMask|StructureNotifyMask|KeyPressMask|ButtonPressMask|FocusChangeMask);
 GC gc=XCreateGC(d,w,0,NULL);XMapWindow(d,w);advance(1);
 bool running=true;
 while(running){
  XEvent e;XNextEvent(d,&e);
  int play=-1;
  switch(e.type){
   case ClientMessage:if((Atom)e.xclient.data.l[0]==del)running=false;break;
   case ConfigureNotify:width=e.xconfigure.width;height=e.xconfigure.height;break;
   case FocusIn:if(selected<0||!ready(selected))advance(1);break;
   case KeyPress:{
    KeySym k=XLookupKeysym(&e.xkey,0);
    if(k==XK_Escape)running=false;
    else if(k==XK_Right||k==XK_Down||k==XK_Tab)advance(1);
    else if(k==XK_Left||k==XK_Up)advance(-1);
    else if(k==XK_Return)play=selected;
    break;
   }
   case ButtonPress:{
    int cw=(width-48)/2,ch=(height-76)/2;
    for(int i=0;i<4;i++){
     int x=16+(i%2)*(cw+16),y=42+(i/2)*(ch+12);
     if(e.xbutton.x>=x&&e.xbutton.x<=x+cw&&e.xbutton.y>=y&&e.xbutton.y<=y+ch)play=i;
    }
    break;
   }
  }
  if(play>=0&&ready(play)){
   char path[64];snprintf(path,sizeof path,"./%s",names[play]);
   XFreeGC(d,gc);XDestroyWindow(d,w);XCloseDisplay(d);
   execl(path,path,(char*)NULL);perror(path);return 1;
  }
  if(running)paint(d,w,gc,width,height);
 }
 XFreeGC(d,gc);XDestroyWindow(d,w);XCloseDisplay(d);return 0;
}
