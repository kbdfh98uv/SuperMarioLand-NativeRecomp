#!/usr/bin/env python3
"""Isolate uncommon tick work without postponing any emulated state updates."""
import argparse
import os
from pathlib import Path
import subprocess as sp
import tempfile

ROOT=Path(__file__).resolve().parents[2]
R=Path('recomp/supermarioland-recomp-main/gbrecomp/runtime')

def replace(s,old,new):
    if s.count(old)!=1:raise ValueError('Runtime changed: '+old[:80])
    return s.replace(old,new,1)

def candidate(source,mode,reference=False):
    begin='void gb_tick(GBContext* ctx, uint32_t cycles) {'
    end='void gb_handle_interrupts(GBContext* ctx) {'
    original=source[source.index(begin):source.index(end)]
    s=source
    # Move RTC and OAM DMA out of the hot function's register-allocation region.
    for name in ('gb_rtc_tick','gb_dma_tick'):
        s=replace(s,'static void '+name+'(', 'static __attribute__((noinline)) void '+name+'(')
    timer='''        uint32_t remaining = cycles;
        while (remaining >= to_edge) {
            increment_tima(ctx);
            remaining -= to_edge;
            to_edge = period;
        }'''
    timer_helper='''static __attribute__((noinline)) void tick_timer_edges(GBContext *ctx, uint32_t remaining, uint32_t period, uint32_t to_edge) {
    do {
        increment_tima(ctx);
        remaining -= to_edge;
        to_edge = period;
    } while (remaining >= to_edge);
}

'''
    speed='''        ctx->speed_switch_halt -= (int32_t)cycles;
        if (ctx->speed_switch_halt <= 0) {
            ctx->speed_switch_halt = 0;
            ctx->halted = 0;
            fprintf(stderr, "[GBRT] Speed switch halt complete, resuming CPU\\n");
        }'''
    speed_helper='''static __attribute__((noinline)) void tick_speed_countdown(GBContext *ctx, uint32_t cycles) {
'''+speed+'''
}

'''
    s=replace(s,speed,'        tick_speed_countdown(ctx, cycles);')
    helpers=speed_helper
    if mode=='edge':
        s=replace(s,timer,'        if (cycles >= to_edge) tick_timer_edges(ctx, cycles, period, to_edge);')
        helpers+=timer_helper
    elif mode!='cold':raise ValueError(mode)
    s=replace(s,begin,helpers+begin)
    if reference:
        # Independent original tick body; same unchanged shared helpers.
        s=replace(s,end,original.replace(begin,'void gb_tick_reference(GBContext* ctx, uint32_t cycles) {')+end)
    return s

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--mode',choices=('cold','edge'),default='edge')
    p.add_argument('--emit',type=Path,help='Write candidate runtime to a private local path')
    p.add_argument('--self-test',action='store_true')
    p.add_argument('--elf32',action='store_true')
    a=p.parse_args()
    source=(ROOT/R/'src/gbrt.c').read_text()
    if a.emit:a.emit.write_text(candidate(source,a.mode))
    if a.self_test:
        with tempfile.TemporaryDirectory() as td:
            t=Path(td);rt=t/'tick.c';rt.write_text(candidate(source,a.mode,True))
            # Reuse independent full-state comparator, adding valid zero/odd deltas,
            # pending sync, 32-bit cycle wrap, and long HALT-like advances.
            test=(ROOT/'stability/experiments/test-tick-differential.c').read_text()
            test=replace(test,'  b=a;bind(&b);uint32_t cycles=(random32()%7)*4+4;', '''  if(i%191==0){a.ctx.cycles=0xfffffffcu;a.ctx.last_sync_cycles=a.ctx.cycles;}
  if(i%193==0)a.ctx.last_sync_cycles=a.ctx.cycles-8;
  b=a;bind(&b);uint32_t cycles=(random32()%7)*4+4;
  if(i%181==0)cycles=0;else if(i%179==0&&!a.ctx.dma.active)cycles=1;else if(i%197==0&&!a.ctx.dma.active)cycles=1024;''')
            testfile=t/'test.c';testfile.write_text(test)
            flags=[os.environ.get('CC','clang'),'-std=gnu11','-O2','-DDX_EXTERNAL_ROM','-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS','-Irecomp','-Ibuild/vendor','-I'+str(R/'include')]
            if a.elf32:flags+=['-m32','-march=i486','-mno-sse','-mno-sse2','-fno-pie','-no-pie']
            sp.run([*flags,str(testfile),'recomp/game.c','recomp/frame-audio.c','build/vendor/minigb_apu.c',str(rt),str(R/'src/ppu.c'),str(R/'src/interpreter.c'),str(R/'src/hwtrace.c'),'-o',str(t/'test')],cwd=ROOT,check=True)
            result=sp.run([str(t/'test')],capture_output=True,text=True,timeout=120)
            if result.returncode:raise SystemExit(result.stderr[-4000:])
            print(a.mode,result.stdout.strip(),flush=True)
    if not (a.emit or a.self_test):p.error('Choose --emit or --self-test')
if __name__=='__main__':main()
