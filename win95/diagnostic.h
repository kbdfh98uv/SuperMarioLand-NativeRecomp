#ifndef SML_WIN_DIAGNOSTIC_H
#define SML_WIN_DIAGNOSTIC_H
/* No QPC dependency or logging in the normal path. timeGetTime measurements
 * are coarse per event but useful summed over one-second sampling windows. */
static H diagnostic;
static D diag_start,diag_frames,diag_draws,diag_paint,diag_audio,diag_wait,diag_save,diag_late,diag_starved,diag_writes,diag_dropped,diag_cached,diag_direct;
static uint32_t profile_now(void){return timeGetTime();}
static char *diag_num(char *p,D n){char a[10];unsigned i=0;do{a[i++]='0'+n%10;n/=10;}while(n);while(i)*p++=a[--i];*p++=',';return p;}
static void diag_clear(D t){diag_start=t;diag_frames=diag_draws=diag_paint=diag_audio=diag_wait=diag_save=diag_late=diag_starved=diag_writes=diag_dropped=diag_cached=diag_direct=0;game_profile_cpu=game_profile_apu=0;}
static void diag_stop(void){game_profile_now=0;if(diagnostic){CloseHandle(diagnostic);diagnostic=0;}}
static void diag_toggle(void){
 if(diagnostic){diag_stop();return;}
 H h=CreateFileA(SML_WINDOW_TITLE ".perf.csv",0x40000000u,1,0,2,0x80,0);
 if(h==(H)(intptr_t)-1)return;
 static const char header[]="elapsed_ms,frames,draws,cpu_ppu_ms,apu_ms,paint_ms,pcm_waveout_ms,wait_ms,save_ms,late_frames,empty_audio,queued_writes,dropped_audio,cached_blits,direct_blits,width,height,light,muted,batched,fast_gdi,gdi_mode,display_bits,stretch,viewport_width,viewport_height,scale_cap,draw_stride\r\n";
 D n;if(!WriteFile(h,header,sizeof header-1,&n,0)||n!=sizeof header-1){CloseHandle(h);return;}
 diagnostic=h;diag_clear(timeGetTime());game_profile_now=profile_now;
}
static void diag_report(bool batch){
 if(!diagnostic)return;
 D t=timeGetTime();if(t-diag_start<1000)return;
 RECT client={0};GetClientRect(window,&client);
 D fields[]={t-diag_start,diag_frames,diag_draws,game_profile_cpu,game_profile_apu,diag_paint,diag_audio,diag_wait,diag_save,diag_late,diag_starved,diag_writes,diag_dropped,diag_cached,diag_direct,(D)client.right,(D)client.bottom,light,muted,batch,fast_gdi,gdi_mode,display_bits,stretch,(D)frame_viewport.w,(D)frame_viewport.h,scale_cap,light?adaptive.stride:1};
 char line[352],*p=line;for(U i=0;i<sizeof fields/sizeof fields[0];i++)p=diag_num(p,fields[i]);p[-1]='\r';*p++='\n';D n;
 if(!WriteFile(diagnostic,line,(D)(p-line),&n,0)||n!=(D)(p-line))diag_stop();
 else diag_clear(t);
}
#endif
