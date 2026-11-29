"""Actual GDI operations into a DIB-backed DC; not a desktop/old-hardware benchmark."""
import ctypes as c
from ctypes import wintypes as w
import statistics
import time
import sys
if sys.platform!='win32': raise SystemExit('Run on Windows')
g=c.WinDLL('gdi32',use_last_error=True);u=c.WinDLL('user32',use_last_error=True)
class BMI(c.Structure):
    _fields_=[('size',w.DWORD),('width',w.LONG),('height',w.LONG),('planes',w.WORD),('bits',w.WORD),('compression',w.DWORD),('image_size',w.DWORD),('xppm',w.LONG),('yppm',w.LONG),('used',w.DWORD),('important',w.DWORD),('colors',w.DWORD*4)]
H=w.HANDLE
def declare(d,n,typ,args):
    f=getattr(d,n);f.restype=typ;f.argtypes=args;return f
create=declare(g,'CreateCompatibleDC',H,[H])
dib=declare(g,'CreateDIBSection',H,[H,c.POINTER(BMI),w.UINT,c.POINTER(c.c_void_p),H,w.DWORD])
select=declare(g,'SelectObject',H,[H,H])
delete=declare(g,'DeleteObject',w.BOOL,[H])
deletedc=declare(g,'DeleteDC',w.BOOL,[H])
brush=declare(g,'GetStockObject',H,[c.c_int])
fill=declare(u,'FillRect',c.c_int,[H,c.POINTER(w.RECT),H])
stretchmode=declare(g,'SetStretchBltMode',c.c_int,[H,c.c_int])
stretch=declare(g,'StretchDIBits',c.c_int,[H,*([c.c_int]*8),c.c_void_p,c.POINTER(BMI),w.UINT,w.DWORD])
flush=declare(g,'GdiFlush',w.BOOL,[])
def info(width,height):return BMI(40,width,-height,1,32,0,0,0,0,0,0,(w.DWORD*4)())
source=(c.c_uint32*(160*144))(*([0xff55aa33]*(160*144)));srcinfo=info(160,144)
for width,height in [(800,600),(1920,1080)]:
    if width*9>height*10: vw,vh=height*10//9,height
    else: vw,vh=width,width*9//10
    x,y=(width-vw)//2,(height-vh)//2
    margins=[w.RECT(0,0,width,y),w.RECT(0,y+vh,width,height),w.RECT(0,y,x,y+vh),w.RECT(x+vw,y,width,y+vh)]
    margins=[r for r in margins if r.right>r.left and r.bottom>r.top]
    dc=create(None);assert dc;bits=c.c_void_p();targetinfo=info(width,height)
    bmp=dib(dc,c.byref(targetinfo),0,c.byref(bits),None,0);assert bmp and bits.value
    prev=select(dc,bmp);assert prev
    black=brush(4);assert black;assert stretchmode(dc,3)
    results=[[],[]];cpu=[[],[]];expected=None
    frames=600
    try:
        for i in range(9):
            for mode in ((0,1) if i%2==0 else (1,0)):
                c.memset(bits,0x77,width*height*4)
                for rect in margins:assert fill(dc,c.byref(rect),black)
                assert flush();start_cpu=time.process_time_ns();start=time.perf_counter_ns()
                for frame in range(frames):
                    source[0]=0xff000000|(frame*65537)
                    if mode==0:
                        for rect in margins:assert fill(dc,c.byref(rect),black)
                    assert stretch(dc,x,y,vw,vh,0,0,160,144,source,c.byref(srcinfo),0,0x00cc0020)>0
                assert flush();results[mode].append((time.perf_counter_ns()-start)/1e9)
                cpu[mode].append((time.process_time_ns()-start_cpu)/1e9)
                data=c.string_at(bits,width*height*4)
                if expected is None:expected=data
                assert data==expected,'GDI destination differs'
        print(f'{width}x{height}: {frames} frames, QPC elapsed medians original {statistics.median(results[0]):.6f}s clipped {statistics.median(results[1]):.6f}s; CPU medians {statistics.median(cpu[0]):.6f}s / {statistics.median(cpu[1]):.6f}s; removed {width*height-vw*vh} margin pixels per frame; equal destination',flush=True)
        print('QPC samples:',results,'CPU samples:',cpu,flush=True)
    finally:select(dc,prev);delete(bmp);deletedc(dc)
