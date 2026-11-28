#!/usr/bin/env python3
"""Compare PPU versions on local, private Land 2 inputs, outside the hash loop."""
import argparse
import os
from pathlib import Path
import statistics
import subprocess as sp
import tempfile

ROOT = Path(__file__).resolve().parents[1]
R = ROOT/'recomp/supermarioland-recomp-main/gbrecomp/runtime'
def run(args, **kw):
    return sp.run([str(x) for x in args], cwd=ROOT, check=True, **kw)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    src=p.add_mutually_exclusive_group(required=True)
    src.add_argument('--baseline-ref')
    src.add_argument('--baseline-file',type=Path)
    p.add_argument('--game',choices=['sml2','sml2dx','both'],default='both')
    p.add_argument('--runs',type=int,default=9)
    p.add_argument('--no-builtin',action='store_true',help='Host experiment approximating freestanding call overhead, not Win32 timing')
    a=p.parse_args()
    if a.runs<3:p.error('At least three runs required')
    original=a.baseline_file.read_bytes() if a.baseline_file else run(['git','show',a.baseline_ref+':'+str((R/'src/ppu.c').relative_to(ROOT))],capture_output=True).stdout
    for game in ('sml2','sml2dx') if a.game=='both' else (a.game,):
        flags=[os.environ.get('CC','cc'),'-O2','-std=gnu11','-DSML2','-DSML_TEST_HOOKS',
               '-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS','-Irecomp','-Ibuild/vendor','-I'+str(R/'include')]
        if a.no_builtin:flags+=['-fno-builtin']
        if game=='sml2':flags+=['-DSML_MONO','-DGB_INDEXED_DMG']
        g=R.parent.parent/('generated_'+game)
        with tempfile.TemporaryDirectory() as tmp:
            t=Path(tmp);before=t/'before.c';before.write_bytes(original)
            rt=t/'runtime.o';aot=t/'aot.o'
            run([*flags,'-Dgb_interpret=gb_aot_execute','-c',R/'src/gbrt.c','-o',rt])
            run([*flags,'-c',ROOT/'aot'/f'{game}.c','-o',aot])
            expected=None;results={'before':[],'after':[]}
            for name,ppu in [('before',before),('after',R/'src/ppu.c')]:
                exe=t/name
                run([*flags,rt,aot,'stability/replay-land2.c','recomp/game.c','recomp/frame-audio.c','build/vendor/minigb_apu.c',g/'rom_rom.c',R/'src/hwtrace.c',R/'src/interpreter.c',ppu,'-o',exe])
                save=t/(name+'.sav');actual=[]
                for phase in ('new','resume'):
                    result=run([exe,phase,save],capture_output=True,timeout=45)
                    assert len(result.stdout.splitlines())==1500
                    actual.append((result.stdout,save.read_bytes()))
                if expected is None:expected=actual
                if actual!=expected:raise SystemExit(f'{game}/{name}: hash/SRAM mismatch')
                print(game,name,'validated',exe.stat().st_size,'bytes',flush=True)
            for i in range(a.runs):
                for name in ('before','after') if i%2==0 else ('after','before'):
                    save=t/(name+'.sav');elapsed=0
                    for j,phase in enumerate(('new','resume')):
                        result=run([t/name,phase,save,'--timing'],capture_output=True,text=True,timeout=45)
                        elapsed+=float(result.stdout.strip().split('=')[1])
                        assert save.read_bytes()==expected[j][1]
                    results[name].append(elapsed);print(game,i+1,name,f'{elapsed:.6f}',flush=True)
            med={k:statistics.median(v) for k,v in results.items()}
            print(game,'median CPU seconds',med,'reduction (%)',100*(1-med['after']/med['before']),flush=True)
if __name__=='__main__':main()
