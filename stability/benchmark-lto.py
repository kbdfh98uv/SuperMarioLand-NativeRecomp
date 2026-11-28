#!/usr/bin/env python3
"""Compare actual Land 2 replays with/without LTO, excluding per-frame hashes from timing."""
import argparse
import os
from pathlib import Path
import statistics
import subprocess as sp
import tempfile

ROOT=Path(__file__).resolve().parents[1]
R=ROOT/'recomp/supermarioland-recomp-main/gbrecomp/runtime'

def run(args, **kw):
    return sp.run(args,cwd=ROOT,check=True,**kw)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--game',choices=['sml2','sml2dx','both'],default='both')
    p.add_argument('--runs',type=int,default=7)
    p.add_argument('--baseline-ppu',type=Path,help='Optional pre-span PPU source, for DX only')
    p.add_argument('--small-aot',action='store_true',help='Include the optional compact memory profile')
    a=p.parse_args()
    if a.runs<3: p.error('At least three runs required')
    for game in ('sml2','sml2dx') if a.game=='both' else (a.game,):
        flags=[os.environ.get('CC','cc'),'-O2','-std=gnu11','-DSML2','-DSML_TEST_HOOKS',
               '-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS',
               '-Irecomp','-Ibuild/vendor','-I'+str(R/'include')]
        if game=='sml2': flags+=['-DSML_MONO','-DGB_INDEXED_DMG']
        g=R.parent.parent/('generated_'+game)
        modes={'normal':(R/'src/ppu.c',[]),'lto':(R/'src/ppu.c',['-flto'])}
        if a.small_aot: modes['small']=(R/'src/ppu.c',['-DSML_AOT_SMALL'])
        if a.baseline_ppu and game=='sml2dx': modes={'pre-span':(a.baseline_ppu.resolve(),[]),**modes}
        with tempfile.TemporaryDirectory() as tmp:
            t=Path(tmp);expected=None;results={k:[] for k in modes}
            for name,(ppu,extra) in modes.items():
                rt=t/(name+'-runtime.o');aot=t/(name+'-aot.o')
                run([*flags,*extra,'-Dgb_interpret=gb_aot_execute','-c',R/'src/gbrt.c','-o',rt])
                run([*flags,*extra,'-c',ROOT/'aot'/f'{game}.c','-o',aot])
                run([*flags,*extra,rt,aot,'stability/replay-land2.c','recomp/game.c','recomp/frame-audio.c',
                     'build/vendor/minigb_apu.c',g/'rom_rom.c',R/'src/hwtrace.c',R/'src/interpreter.c',ppu,'-o',t/name])
                save=t/(name+'.sav');actual=[]
                for phase in ('new','resume'):
                    result=run([t/name,phase,save],capture_output=True,timeout=45)
                    assert len(result.stdout.splitlines())==1500
                    actual.append((result.stdout,save.read_bytes()))
                if expected is None: expected=actual
                if actual!=expected: raise SystemExit(f'{game}/{name}: hash/SRAM mismatch')
                print(game,name,'validated', (t/name).stat().st_size,'bytes',flush=True)
            names=list(modes)
            for i in range(a.runs):
                for name in names[i%len(names):]+names[:i%len(names)]:
                    save=t/(name+'.sav');elapsed=0
                    for j,phase in enumerate(('new','resume')):
                        result=run([t/name,phase,save,'--timing'],capture_output=True,text=True,timeout=45)
                        elapsed+=float(result.stdout.strip().split('=')[1])
                        assert save.read_bytes()==expected[j][1]
                    results[name].append(elapsed)
                    print(game,i+1,name,f'{elapsed:.6f}',flush=True)
            med={k:statistics.median(v) for k,v in results.items()}
            print(game,'median CPU seconds',med,flush=True)
            print(game,'LTO reduction (%)',100*(1-med['lto']/med['normal']),flush=True)
            if 'pre-span' in med: print(game,'PPU reduction (%)',100*(1-med['normal']/med['pre-span']),flush=True)
if __name__=='__main__': main()
