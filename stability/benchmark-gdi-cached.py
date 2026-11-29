"""ROM-free GDI direct vs cached native-size surface benchmark on Windows.
Memory DIB targets are not physical display-driver timings."""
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
I=c.c_int
U=w.UINT
D=w.DWORD
P=c.c_void_p
def declare(name,result,args):
    f=getattr(g,name);f.restype=result;f.argtypes=args;return f
create=declare('CreateCompatibleDC',H,[H]);bitmap=declare('CreateCompatibleBitmap',H,[H,I,I]);dib=declare('CreateDIBSection',H,[H,c.POINTER(BMI),U,c.POINTER(P),H,D]);select=declare('SelectObject',H,[H,H]);delete=declare('DeleteObject',w.BOOL,[H]);deletedc=declare('DeleteDC',w.BOOL,[H]);stretchmode=declare('SetStretchBltMode',I,[H,I]);stretch=declare('StretchDIBits',I,[H,*([I]*8),P,c.POINTER(BMI),U,D]);upload=declare('SetDIBitsToDevice',I,[H,I,I,D,D,I,I,U,U,P,c.POINTER(BMI),U]);blit=declare('StretchBlt',w.BOOL,[H,I,I,I,I,H,I,I,I,I,D]);flush=declare('GdiFlush',w.BOOL,[])
colors=[0x00faf6ef,0x009fa0a0,0x004c4949,0x00090909]
def info(width,height,depth):
    b=BMI();b.size=40;b.width=width;b.height=-height;b.planes=1;b.bits=depth
    if depth==8:
        b.used=4;b.important=4
        for i,color in enumerate(colors):b.colors[i]=color
    return b
for source_depth in (8,32):
    indices=[(x//7+y//5)%4 for y in range(144) for x in range(160)]
    source=(c.c_uint8*len(indices))(*indices) if source_depth==8 else (c.c_uint32*len(indices))(*[colors[i] for i in indices])
    srcinfo=info(160,144,source_depth)
    for width,height in ((320,288),(640,576),(710,639)):
        for depth in (16,32):
            dc=create(None);assert dc
            bits=P();target=info(width,height,depth);dst=dib(dc,c.byref(target),0,c.byref(bits),None,0);assert dst and bits.value
            old=select(dc,dst);assert old and stretchmode(dc,3)
            mem=create(dc);assert mem
            bm=bitmap(dc,160,144);assert bm
            prev=select(mem,bm);assert prev
            stride=((width*depth+31)//32)*4;nbytes=stride*height
            times=[[],[]];cpu=[[],[]];expected=None;equal=True
            try:
                for k in range(5):
                    for mode in ((0,1) if k%2==0 else (1,0)):
                        assert flush();c.memset(bits,0,nbytes)
                        t=time.perf_counter_ns();p=time.process_time_ns()
                        for frame in range(150):
                            source[0]=(frame%4) if source_depth==8 else colors[frame%4]
                            if mode:
                                assert upload(mem,0,0,160,144,0,0,0,144,source,c.byref(srcinfo),0)==144
                                assert blit(dc,0,0,width,height,mem,0,0,160,144,0x00cc0020)
                            else:assert stretch(dc,0,0,width,height,0,0,160,144,source,c.byref(srcinfo),0,0x00cc0020)>0
                        assert flush();times[mode].append((time.perf_counter_ns()-t)/1e9);cpu[mode].append((time.process_time_ns()-p)/1e9)
                        raw=c.string_at(bits,nbytes)
                        if depth==32:raw=bytes(v for j,v in enumerate(raw) if j%4!=3)
                        if expected is None:expected=raw
                        elif raw!=expected:equal=False
                print('source',source_depth,'target',width,height,depth,'equal',equal,'seconds direct/cached',*[statistics.median(x) for x in times],'CPU',*[statistics.median(x) for x in cpu],flush=True)
                # GDI may choose a different nearest-neighbor sample at fractional
                # scales. Exact integer-scale equivalence is mandatory.
                if width%160==0 and height%144==0:assert equal,'Integer-scale pixels differ'
            finally:
                select(mem,prev);delete(bm);deletedc(mem);select(dc,old);delete(dst);deletedc(dc)
