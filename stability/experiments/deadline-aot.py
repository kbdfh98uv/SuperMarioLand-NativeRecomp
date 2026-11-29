#!/usr/bin/env python3
"""Conservative local AOT deadline experiment; never modify release source in place."""
import argparse
from pathlib import Path
import re
import subprocess as sp
import tempfile
import os

ROOT=Path(__file__).resolve().parents[2]
R=Path('recomp/supermarioland-recomp-main/gbrecomp/runtime')
SCHEDULER=r'''
#include "ppu.h"
typedef struct { uint32_t pending, deadline; } SMLDeadline;
static inline void deadline_flush(GBContext *ctx,SMLDeadline *d) {
    if(d->pending){uint32_t n=d->pending;d->pending=d->deadline=0;gb_tick(ctx,n);}
}
static __attribute__((noinline)) uint32_t deadline_next(GBContext *ctx) {
#ifdef GB_TICK_DEBUG
    (void)ctx;return 0;
#else
    static const uint16_t lengths[]={CYCLES_HBLANK,CYCLES_SCANLINE,CYCLES_OAM_SCAN,CYCLES_PIXEL_DRAW};
    static const uint16_t periods[]={1024,16,64,256};
    GBPPU *p=(GBPPU*)ctx->ppu;
    if(ctx->rtc.active||ctx->dma.active||ctx->speed_switch_halt||ctx->ime_pending||ctx->halted||ctx->stopped||ctx->frame_done||ctx->last_sync_cycles!=ctx->cycles||
       (ctx->ime&&(ctx->io[0x0f]&ctx->io[0x80]&31))||!p||!(p->lcdc&LCDC_LCD_ENABLE)||p->mode>=4||p->mode_cycles>=lengths[p->mode])return 0;
    uint32_t remaining=lengths[p->mode]-p->mode_cycles;
    if(ctx->model==GB_MODEL_CGB&&(ctx->io[0x4d]&128))remaining*=2;
    unsigned tac=ctx->io[7];
    if(tac&4){uint32_t period=periods[tac&3],edge=period-(ctx->div_counter&(period-1));if(edge<remaining)remaining=edge;}
    return remaining;
#endif
}
static inline void deadline_tick(GBContext *ctx,SMLDeadline *d,uint32_t cycles) {
    if(!d->pending)d->deadline=deadline_next(ctx);
    d->pending+=cycles;
    if(d->pending>=d->deadline)deadline_flush(ctx,d);
}
'''
# Only register/flag operations; exclude CB, jumps, memory, all interrupt state changes.
PURE={0x00,0x01,0x03,0x04,0x05,0x06,0x07,0x09,0x0b,0x0c,0x0d,0x0e,0x0f,
      0x11,0x13,0x14,0x15,0x16,0x17,0x19,0x1b,0x1c,0x1d,0x1e,0x1f,
      0x21,0x23,0x24,0x25,0x26,0x27,0x29,0x2b,0x2c,0x2d,0x2e,0x2f,
      0x31,0x33,0x37,0x39,0x3b,0x3c,0x3d,0x3e,0x3f,0xc6,0xce,0xd6,0xde,0xe6,0xe8,0xee,0xf6,0xf8,0xf9,0xfe}
PURE.update(op for op in range(0x40,0x80) if op&7!=6 and (op>>3)&7!=6)
PURE.update(op for op in range(0x80,0xc0) if op&7!=6)

def rewrite(source):
    start='void gb_aot_execute(GBContext* ctx,uint16_t addr){'
    if source.count(start)!=1:raise ValueError('Only compact Land 2 generated AOT supported')
    # Insert scheduler once before the dispatcher. Flush before RAM guards.
    source=source.replace(start,SCHEDULER+'\n'+start+'\nSMLDeadline deadline={0,0};',1)
    source=source.replace('uint16_t pc=ctx->pc;','uint16_t pc=ctx->pc;\nif(pc>=0x8000)deadline_flush(ctx,&deadline);',1)
    pattern=r'\{ const uint8_t opcode=0x([0-9a-f]{2});'
    matches=list(re.finditer(pattern,source));out=[];at=0;pure=0
    for i,m in enumerate(matches):
        end=matches[i+1].start() if i+1<len(matches) else len(source)
        block=source[m.start():end];op=int(m[1],16)
        out.append(source[at:m.start()]);at=end
        if op in PURE:
            # Fail closed if the generated body no longer ends in a single ordinary tick.
            tail='gb_tick(ctx, cycles+extra_cycles); }'
            body=block[:block.index(tail)]
            if re.search(r'\b(return|gb_(?:read|write|push|pop|tick|halt|stop|interpret)|gbrt_log_trace)\b|ctx->(?:ime|io|stopped|halted|cycles)',body):raise ValueError('Unexpected pure body '+hex(op))
            block=block.replace(tail,'deadline_tick(ctx,&deadline,cycles+extra_cycles); }',1);pure+=1
        else:
            block=block.replace('{ const uint8_t opcode=', '{ deadline_flush(ctx,&deadline); const uint8_t opcode=',1)
        out.append(block)
    result=''.join(out)+source[at:]
    if not pure:raise ValueError('No pure handlers')
    tail='}\n}\nreturn;\nmissing: MISS();'
    if result.count(tail)!=1:raise ValueError('Dispatcher tail changed')
    return result.replace(tail,'}\n}\ndeadline_flush(ctx,&deadline);\nreturn;\nmissing: deadline_flush(ctx,&deadline); MISS();',1)

def test(root):
    src=(root/'stability/experiments/test-tick-differential.c').read_text()
    src=src.replace('extern void gb_tick_reference(GBContext*,uint32_t);',SCHEDULER)
    src=src.replace('  gb_tick_reference(&a.ctx,cycles);gb_tick(&b.ctx,cycles);check();', '''  SMLDeadline deadline={0,0};
  for(unsigned j=0,n=1+(random32()&15);j<n;j++){
   gb_tick(&a.ctx,cycles);deadline_tick(&b.ctx,&deadline,cycles);
   assert(a.ctx.stopped==b.ctx.stopped);
   if(a.ctx.stopped)break;
   cycles=(random32()%7)*4+4;
  }
  deadline_flush(&b.ctx,&deadline);check();''')
    if 'gb_tick_reference(' in src:raise ValueError('Test rewrite failed')
    with tempfile.TemporaryDirectory() as td:
        t=Path(td);p=t/'test.c';p.write_text(src)
        flags=[os.environ.get('CC','clang'),'-O2','-std=gnu11','-DDX_EXTERNAL_ROM','-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS','-Irecomp','-Ibuild/vendor','-I'+str(R/'include')]
        if os.environ.get('SML_ELF32'):flags+=['-m32','-march=i486','-mno-sse','-mno-sse2','-fno-pie','-no-pie']
        sp.run([*flags,str(p),'recomp/game.c','recomp/frame-audio.c','build/vendor/minigb_apu.c',str(R/'src/gbrt.c'),str(R/'src/ppu.c'),str(R/'src/interpreter.c'),str(R/'src/hwtrace.c'),'-o',str(t/'test')],cwd=root,check=True)
        p=sp.run([str(t/'test')],capture_output=True,text=True,timeout=180)
        if p.returncode:raise SystemExit(p.stderr[-3000:])
        print('200000 randomized deadline sequences: full state and stop boundaries match',flush=True)

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--root',type=Path,default=ROOT);p.add_argument('--self-test',action='store_true');p.add_argument('--input',type=Path);p.add_argument('--output',type=Path);a=p.parse_args()
    if a.self_test:test(a.root.resolve())
    if a.input and a.output:a.output.write_text(rewrite(a.input.read_text()))
    elif not a.self_test:p.error('Choose --self-test or --input/--output')
if __name__=='__main__':main()
