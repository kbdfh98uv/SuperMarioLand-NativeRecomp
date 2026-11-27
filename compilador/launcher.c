/* Minimal Win64 launcher. No CRT, SDK or external runtime. */
#include <stdint.h>
#include <stddef.h>
#define IMP __declspec(dllimport)
IMP unsigned GetModuleFileNameW(void*, wchar_t*, unsigned);
IMP unsigned GetSystemDirectoryW(wchar_t*, unsigned);
IMP int MessageBoxW(void*, const wchar_t*, const wchar_t*, unsigned);
IMP void *ShellExecuteW(void*, const wchar_t*, const wchar_t*, const wchar_t*, const wchar_t*, int);
IMP void ExitProcess(unsigned);
#define CAP 32768
static wchar_t root[CAP], powershell[CAP], args[CAP];
static unsigned length(const wchar_t *s) { unsigned n=0; while(s[n]) ++n; return n; }
static int append(wchar_t *dst,const wchar_t *src) {
    unsigned a=length(dst),b=length(src),i;
    if(a+b>=CAP) return 0;
    for(i=0;i<=b;i++) dst[a+i]=src[i];
    return 1;
}
static void fail(void) {
    MessageBoxW(0,L"No se pudo abrir el compilador. Prueba Abrir compilador.cmd para ver el error.",L"Super Mario Land Recomp",0x10);
    ExitProcess(1);
}
void entry(void) {
    unsigned n=GetModuleFileNameW(0,root,CAP);
    if(!n||n>=CAP) { fail(); return; }
    while(n&&root[n-1]!=L'\\'&&root[n-1]!=L'/') --n;
    if(!n) { fail(); return; }
    root[n]=0;
    n=GetSystemDirectoryW(powershell,CAP);
    if(!n||n>=CAP||!append(powershell,L"\\WindowsPowerShell\\v1.0\\powershell.exe")||
       !append(args,L"-NoProfile -STA -WindowStyle Hidden -ExecutionPolicy Bypass -File \"")||
       !append(args,root)||!append(args,L"compilador\\gui.ps1\"")) { fail(); return; }
    if((uintptr_t)ShellExecuteW(0,L"open",powershell,args,root,0)<=32) { fail(); return; }
    ExitProcess(0);
}
