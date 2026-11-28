#!/usr/bin/env python3
"""Hash-checked Land 2 compiler/runtime variants and optional gprof diagnostics."""
import argparse
import os
from pathlib import Path
import statistics
import subprocess as sp
import tempfile

ROOT=Path(__file__).resolve().parents[1]
R=ROOT/'recomp/supermarioland-recomp-main/gbrecomp/runtime'

def run(args,**kw):
    return sp.run([str(x) for x in args],cwd=ROOT,check=True,**kw)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--game',choices=['sml2','sml2dx','both'],default='both')
    p.add_argument('--runs',type=int,default=9)
    p.add_argument('--runtime-variant',type=Path,help='Compare alternate gbrt.c against production at -O2')
    p.add_argument('--profile',action='store_true',help='Also aggregate 12 instrumented GNU gprof runs (not benchmark timings)')
    a=p.parse_args()
    if a.runs<3:p.error('At least three repetitions required')
    if a.runtime_variant:a.runtime_variant=a.runtime_variant.resolve()
    for game in ('sml2','sml2dx') if a.game=='both' else (a.game,):
        flags=[os.environ.get('CC','gcc'),'-std=gnu11','-DSML2','-DSML_TEST_HOOKS',
               '-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS',
               '-Irecomp','-Ibuild/vendor','-I'+str(R/'include')]
        if game=='sml2':flags+=['-DSML_MONO','-DGB_INDEXED_DMG']
        g=R.parent.parent/('generated_'+game)
        normal=R/'src/gbrt.c'
        modes={'O2':(normal,['-O2'])}
        if a.runtime_variant:modes['variant']=(a.runtime_variant,['-O2'])
        else:modes.update({'O3':(normal,['-O3']),'Os':(normal,['-Os'])})
        with tempfile.TemporaryDirectory() as temp:
            t=Path(temp);expected=None;results={name:[] for name in modes}
            def build(name,rt,opt):
                obj=t/(name+'-runtime.o');aot=t/(name+'-aot.o');exe=t/name
                run([*flags,*opt,'-Dgb_interpret=gb_aot_execute','-c',rt,'-o',obj])
                run([*flags,*opt,'-c',ROOT/'aot'/f'{game}.c','-o',aot])
                run([*flags,*opt,obj,aot,'stability/replay-land2.c','recomp/game.c','recomp/frame-audio.c',
                     'build/vendor/minigb_apu.c',g/'rom_rom.c',R/'src/hwtrace.c',R/'src/interpreter.c',R/'src/ppu.c','-o',exe])
                print(game,name,exe.stat().st_size,'bytes',flush=True)
                return exe
            for name,(rt,opt) in modes.items():
                exe=build(name,rt,opt);save=t/(name+'.sav');actual=[]
                for phase in ('new','resume'):
                    result=run([exe,phase,save],capture_output=True,timeout=45)
                    assert len(result.stdout.splitlines())==1500
                    actual.append((result.stdout,save.read_bytes()))
                if expected is None:expected=actual
                if actual!=expected:raise SystemExit(f'{game}/{name}: hash/SRAM mismatch')
            names=list(modes)
            for i in range(a.runs):
                for name in names[i%len(names):]+names[:i%len(names)]:
                    save=t/(name+'.sav');elapsed=0
                    for j,phase in enumerate(('new','resume')):
                        result=run([t/name,phase,save,'--timing'],capture_output=True,text=True,timeout=45)
                        elapsed+=float(result.stdout.strip().split('=')[1])
                        assert save.read_bytes()==expected[j][1]
                    results[name].append(elapsed);print(game,i+1,name,f'{elapsed:.6f}',flush=True)
            print(game,'median CPU seconds',{k:statistics.median(v) for k,v in results.items()},flush=True)
            if a.profile:
                exe=build('profile',normal,['-O2','-pg']);save=t/'profile.sav'
                for i in range(12):
                    env=os.environ.copy();env['GMON_OUT_PREFIX']=str(t/f'gmon-{i}')
                    run([exe,'new' if i%2==0 else 'resume',save,'--timing'],env=env,stdout=sp.DEVNULL,timeout=45)
                profiles=sorted(t.glob('gmon-*'))
                if len(profiles)!=12:raise SystemExit('Missing gprof data; GNU profiling support required.')
                result=run(['gprof','-b',exe,*profiles],capture_output=True,text=True)
                print(result.stdout.split('Call graph')[0],flush=True)
if __name__=='__main__':main()
