#!/usr/bin/env python3
"""Compare the optional small Land 1 AOT fallback with the usual block recompiler."""
import os
from pathlib import Path
import argparse
import re
import statistics
import subprocess as sp
import tempfile
ROOT=Path(__file__).resolve().parents[1]
R=ROOT/'recomp/supermarioland-recomp-main/gbrecomp/runtime'
def run(args,**kw):
    return sp.run([str(x) for x in args],cwd=ROOT,check=True,**kw)
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--runs',type=int,default=7)
    p.add_argument('--game',choices=['mono','dx','both'],default='both')
    a=p.parse_args()
    if a.runs<3:p.error('At least three runs required')
    for game in ('mono','dx') if a.game=='both' else (a.game,):
        g=R.parent.parent/('generated' if game=='mono' else 'generated_dx')
        flags=[os.environ.get('CC','clang'),'-std=gnu11','-DGB_RECOMPILED_DISPATCH','-DSML_TEST_HOOKS',
               '-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS',
               '-Irecomp','-Ibuild/vendor','-I'+str(R/'include'),'-I'+str(g)]
        if game=='mono':flags+=['-DSML_MONO']
        legacy=ROOT/'stability/resultados/legacy'
        tests=[((str(i),),legacy/f'mono{i}.hash') for i in (0,1)] if game=='mono' else [
            (('0',str(l),'650'),legacy/f'0-{l}.hash') for l in range(12)]+[
            (('8',str(l),'650'),ROOT/f'stability/resultados/independiente/hybrid-{l}.hash') for l in range(12)]
        with tempfile.TemporaryDirectory() as tmp:
            t=Path(tmp);rt=t/'runtime.o';rom=t/'rom.o'
            run([*flags,'-Os','-Dgb_interpret=gb_aot_execute','-w','-c',g/'rom.c','-o',rom])
            run([*flags,'-O2','-Dgb_interpret=gb_aot_execute','-c',R/'src/gbrt.c','-o',rt])
            expected=[];results={'normal':[],'small':[]}
            for mode in results:
                obj=t/(mode+'.o');exe=t/mode
                run([*flags,'-O2',*(['-DSML_AOT_SMALL'] if mode=='small' else []),'-w','-c',ROOT/'aot'/f'{game}.c','-o',obj])
                run([*flags,'-O2',rom,rt,obj,'stability/coverage.c','recomp/game.c','recomp/frame-audio.c',
                     'build/vendor/minigb_apu.c',g/'rom_rom.c',R/'src/ppu.c',R/'src/interpreter.c',R/'src/hwtrace.c','-o',exe])
                print(game,mode,exe.stat().st_size,'bytes; AOT object',obj.stat().st_size,flush=True)
                for index,(args,ref) in enumerate(tests):
                    save=t/(mode+'.sav')
                    env={k:v for k,v in os.environ.items() if k not in ('NO_HASH','SML_SAVE_DUMP')}
                    env['SML_SAVE_DUMP']=str(save)
                    out=run([exe,*args],capture_output=True,timeout=45,env=env)
                    assert out.stdout.strip()==ref.read_bytes().strip(),(game,mode,args)
                    actual=(out.stdout,save.read_bytes())
                    if mode=='normal':expected.append(actual)
                    elif expected[index]!=actual:raise SystemExit(f'{game}/{args}: full SRAM or output mismatch')
                    print(game,mode,args,'OK',flush=True)
            for i in range(a.runs):
                for mode in ('normal','small') if i%2==0 else ('small','normal'):
                    total=0
                    env={k:v for k,v in os.environ.items() if k!='SML_SAVE_DUMP'}
                    env['NO_HASH']='1'
                    for args,_ in tests[:(2 if game=='mono' else 12)]:
                        out=run([t/mode,*args],capture_output=True,text=True,timeout=45,env=env)
                        total+=float(re.search(r'CPU ([0-9.]+)s',out.stderr)[1])
                    results[mode].append(total);print(game,i+1,mode,total,flush=True)
            print(game,'median CPU seconds',{k:statistics.median(v) for k,v in results.items()},flush=True)
if __name__=='__main__':main()
