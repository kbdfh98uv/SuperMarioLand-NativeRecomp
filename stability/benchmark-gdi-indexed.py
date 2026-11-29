"""Compare equal 8/32-bpp source DIBs on Windows memory DCs, not physical hardware."""
import ctypes as c
from ctypes import wintypes as w
import statistics
import sys
import time
if sys.platform!='win32':raise SystemExit('Run on Windows')
g=c.WinDLL('gdi32',use_last_error=True)
class BMI(c.Structure):
    _fields_=[('size',w.DWORD),('width',w.LONG),('height',w.LONG),('planes',w.WORD),('bits',w.WORD),('compression',w.DWORD),('image_size',w.DWORD),('xppm',w.LONG),('yppm',w.LONG),('used',w.DWORD),('important',w.DWORD),('colors',w.DWORD*256)]
H=w.HANDLE
def declare(name,result,args):
    f=getattr(g,name);f.restype=result;f.argtypes=args;return f
create=declare('CreateCompatibleDC',H,[H]);dib=declare('CreateDIBSection',H,[H,c.POINTER(BMI),w.UINT,c.POINTER(c.c_void_p),H,w.DWORD]);select=declare('SelectObject',H,[H,H]);delete=declare('DeleteObject',w.BOOL,[H]);deletedc=declare('DeleteDC',w.BOOL,[H]);stretchmode=declare('SetStretchBltMode',c.c_int,[H,c.c_int]);stretch=declare('StretchDIBits',c.c_int,[H,*([c.c_int]*8),c.c_void_p,c.POINTER(BMI),w.UINT,w.DWORD]);flush=declare('GdiFlush',w.BOOL,[])
# 64 distinct RGB555-derived colors, reserved high byte zero.
colors=[((i&3)*82<<16)|(((i>>2)&3)*82<<8)|(((i>>4)&3)*82) for i in range(64)]
def info(width,height,depth):
    b=BMI();b.size=40;b.width=width;b.height=-height;b.planes=1;b.bits=depth
    if depth==8:
        b.used=64;b.important=64
        for i,color in enumerate(colors):b.colors[i]=color
    return b
indices=(c.c_uint8*(160*144))(*[(i*13+(i//160)*7)%64 for i in range(160*144)])
rgb=(c.c_uint32*(160*144))(*[colors[i] for i in indices]);sources=[rgb,indices];infos=[info(160,144,32),info(160,144,8)]
for width,height in ((320,288),(640,480)):
    for depth in (8,16,32):
        dc=create(None);assert dc
        bits=c.c_void_p();target=info(width,height,depth);bmp=dib(dc,c.byref(target),0,c.byref(bits),None,0);assert bmp and bits.value
        prev=select(dc,bmp);assert prev and stretchmode(dc,3)
        stride=((width*depth+31)//32)*4;nbytes=stride*height
        results=[[],[]];cpus=[[],[]];equal=True;expected=None
        try:
            for i in range(7):
                for mode in ((0,1) if i%2==0 else (1,0)):
                    c.memset(bits,0,nbytes);assert flush()
                    start_cpu=time.process_time_ns();start=time.perf_counter_ns()
                    for frame in range(300):
                        sources[mode][0]=colors[frame%64] if mode==0 else frame%64
                        assert stretch(dc,0,0,width,height,0,0,160,144,sources[mode],c.byref(infos[mode]),0,0x00cc0020)>0
                    assert flush();results[mode].append((time.perf_counter_ns()-start)/1e9);cpus[mode].append((time.process_time_ns()-start_cpu)/1e9)
                    raw=c.string_at(bits,nbytes)
                    if depth==32:raw=bytes(v for j,v in enumerate(raw) if j%4!=3)
                    elif depth==8:
                        # Compare displayed colors rather than palette entry identities.
                        raw=tuple(target.colors[k] for k in raw)
                    if expected is None:expected=raw
                    elif raw!=expected:equal=False
            print(width,height,depth,'equal pixels',equal,'QPC seconds normal/indexed',*[statistics.median(v) for v in results], 'CPU seconds',*[statistics.median(v) for v in cpus],flush=True)
            print('QPC samples',results,'CPU samples',cpus,flush=True)
            if not equal:print('Not equivalent; do not use timing to recommend this path',flush=True)
        finally:select(dc,prev);delete(bmp);deletedc(dc)
