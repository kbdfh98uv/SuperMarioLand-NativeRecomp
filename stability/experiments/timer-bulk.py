#!/usr/bin/env python3
"""Reproduce the isolated bulk-TIMA experiment, leaving production source unchanged."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
ROOT=Path(__file__).resolve().parents[2]
R=ROOT/'recomp/supermarioland-recomp-main/gbrecomp/runtime'
OLD="""        uint32_t remaining = cycles;
        while (remaining >= to_edge) {
            increment_tima(ctx);
            remaining -= to_edge;
            to_edge = period;
        }"""
NEW="""        if (cycles >= to_edge) {
            uint32_t remaining = cycles - to_edge;
            if (remaining < period) increment_tima(ctx);
            else {
                static const uint8_t shifts[4] = { 10, 4, 6, 8 };
                uint32_t edges = 1 + (remaining >> shifts[tac & 3]);
                uint32_t until_reload = 256u - ctx->io[0x05];
                if (edges < until_reload) ctx->io[0x05] += edges;
                else {
                    uint8_t reload = ctx->io[0x06];
                    ctx->io[0x05] = reload + (edges - until_reload) % (256u - reload);
                    ctx->io[0x0F] |= 4;
                }
            }
        }"""
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--export',type=Path,help='Write experimental gbrt.c for the engine benchmark')
    a=p.parse_args()
    s=(R/'src/gbrt.c').read_text()
    if s.count(OLD)!=1:raise SystemExit('Runtime changed; re-audit the experiment')
    candidate=s.replace(OLD,NEW)
    start=s.index('void gb_tick(GBContext* ctx, uint32_t cycles) {')
    marker='void gb_handle_interrupts(GBContext* ctx) {'
    end=s.index(marker,start)
    reference=s[start:end].replace('void gb_tick(', 'void gb_tick_reference(',1)
    dual=candidate.replace(marker,reference+marker,1)
    test=Path(__file__).with_name('test-tick-differential.c').read_text()
    short='uint32_t cycles=(random32()%7)*4+4;'
    if test.count(short)!=1:raise SystemExit('Differential test changed; re-audit')
    test=test.replace(short,'uint32_t cycles=(i%67==0)?(random32()%65536):(random32()%7)*4+4;')
    with tempfile.TemporaryDirectory() as tmp:
        t=Path(tmp);(t/'tick.c').write_text(dual);(t/'test.c').write_text(test)
        flags=[os.environ.get('CC','gcc'),'-std=gnu11','-O2','-DDX_EXTERNAL_ROM',
               '-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS','-Irecomp','-Ibuild/vendor','-I'+str(R/'include')]
        sources=[t/'test.c','recomp/game.c','recomp/frame-audio.c','build/vendor/minigb_apu.c',t/'tick.c',R/'src/ppu.c',R/'src/interpreter.c',R/'src/hwtrace.c']
        subprocess.run([*flags,*map(str,sources),'-o',str(t/'test')],cwd=ROOT,check=True)
        result=subprocess.run([str(t/'test')],cwd=ROOT,capture_output=True,text=True)
        if result.returncode:
            print(result.stderr);raise SystemExit(result.returncode)
        print(result.stdout,end='')
    if a.export:
        dest=a.export.resolve()
        if dest== (R/'src/gbrt.c').resolve():raise SystemExit('Refusing to replace production source')
        # Exclusive creation prevents overwriting any existing file.
        with dest.open('x') as f:f.write(candidate)
if __name__=='__main__':main()
