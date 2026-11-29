#!/usr/bin/env python3
"""Isolated experiment: preserve historical RGB with a deferred indexed surface.
The patch changes the CGB display API; do not use it to build release frontends.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess as sp
import tempfile

ROOT=Path(__file__).resolve().parents[1]
REL=Path('recomp/supermarioland-recomp-main/gbrecomp/runtime')

def run(args,root,**kw):
    return sp.run([str(x) for x in args],cwd=root,check=True,**kw)

def restore_pre_oam(work,patch):
    """Restore the exact pre-cache baseline in a disposable experiment tree."""
    if not patch.is_file():
        raise FileNotFoundError(patch)
    check=sp.run(['git','apply','--reverse','--check',str(patch)],cwd=work,capture_output=True)
    if check.returncode==0:
        run(['git','apply','--reverse',patch],work)
    else:
        # Already pre-cache is valid; neither direction means incompatible source.
        run(['git','apply','--check',patch],work)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--root',type=Path,default=ROOT)
    p.add_argument('--patch',type=Path,default=None)
    p.add_argument('--self-test',action='store_true',help='ROM-free differential tests only')
    p.add_argument('--game',choices=['dx','sml2dx','both'],default='both')
    p.add_argument('--runs',type=int,default=9)
    a=p.parse_args();root=a.root.resolve()
    patch=a.patch.resolve() if a.patch else root/'stability/experiments/cgb-indexed-hybrid.patch'
    if a.runs<3:p.error('At least three rotated repetitions required')
    cc=os.environ.get('CC','clang')
    with tempfile.TemporaryDirectory(prefix='sml-cgb-hybrid-') as td:
        t=Path(td);candidate=t/'candidate';candidate.mkdir()
        for name in ('recomp','build','aot','stability'):
            shutil.copytree(root/name,candidate/name,ignore=shutil.ignore_patterns('local','__pycache__','*.trace','*.o','*.obj',*(['generated*','mono.c','dx.c','sml2.c','sml2dx.c'] if a.self_test else [])))
        restore_pre_oam(candidate,root/'stability/experiments/oam-cache.patch' if (root/'stability/experiments/oam-cache.patch').is_file() else ROOT/'stability/experiments/oam-cache.patch')
        normal=t/'normal'
        if not a.self_test:shutil.copytree(candidate,normal)
        run(['git','apply','--check',patch],candidate)
        run(['git','apply',patch],candidate)
        flags=[cc,'-O2','-std=gnu11','-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS','-Irecomp','-Ibuild/vendor','-I'+str(REL/'include')]
        common=['recomp/game.c','recomp/frame-audio.c','build/vendor/minigb_apu.c',REL/'src/ppu.c',REL/'src/interpreter.c',REL/'src/hwtrace.c']
        run([*flags,'-DSML_PPU_TEST','-DDX_EXTERNAL_ROM','stability/test-ppu-spans.c',*common,REL/'src/gbrt.c','-o',t/'test'],candidate)
        run([t/'test'],candidate)
        if a.self_test:return
        for game in ('sml2dx','dx') if a.game=='both' else (a.game,):
            land2=game=='sml2dx';g=REL.parent.parent/('generated_'+game)
            f=flags+['-DSML_TEST_HOOKS','-DSML2' if land2 else '-DGB_RECOMPILED_DISPATCH','-I'+str(g)]
            cases=[('new',),('resume',)] if land2 else [(str(v),str(l),'650') for v in (0,8) for l in range(12)]
            modes=('normal','indexed','forced-rgb');expected=[]
            for mode in modes:
                work=normal if mode=='normal' else candidate
                extra=['-DFORCE_RGB'] if mode=='forced-rgb' else []
                exe=t/(game+'-'+mode);save=exe.with_suffix('.sav');objects=[]
                for src,opt,alias in [(REL/'src/gbrt.c','-O2',True),(Path('aot')/(game+'.c'),'-O2',False)]+([] if land2 else [(g/'rom.c','-Os',True)]):
                    obj=t/(exe.name+'-'+src.stem+'.o')
                    run([*f,*extra,opt,*(['-Dgb_interpret=gb_aot_execute'] if alias else []),'-w','-c',src,'-o',obj],work);objects.append(obj)
                test='stability/replay-land2.c' if land2 else 'stability/coverage.c'
                run([*f,*extra,*objects,test,*common,g/'rom_rom.c','-o',exe],work)
                indexed=rgb=0
                for j,args in enumerate(cases):
                    env=os.environ.copy();env['SML_SAVE_DUMP']=str(save);env.pop('NO_HASH',None)
                    out=run([exe,*args,*([save] if land2 else [])],work,capture_output=True,env=env,timeout=60)
                    actual=(out.stdout,save.read_bytes())
                    if mode=='normal':
                        if not land2:
                            ref=root/('stability/resultados/legacy/0-'+args[1]+'.hash' if args[0]=='0' else 'stability/resultados/independiente/hybrid-'+args[1]+'.hash')
                            assert out.stdout.strip()==ref.read_bytes().strip()
                        expected.append(actual)
                    else:
                        assert actual==expected[j],(game,mode,args)
                        m=re.search(rb'indexed=(\d+) rgb=(\d+)',out.stderr);assert m
                        indexed+=int(m[1]);rgb+=int(m[2])
                print(game,mode,'hash/SRAM OK',exe.stat().st_size,'indexed',indexed,'rgb',rgb,flush=True)
            results={mode:[] for mode in modes}
            for i in range(a.runs):
                for mode in modes[i%3:]+modes[:i%3]:
                    exe=t/(game+'-'+mode);save=exe.with_suffix('.sav');total=0
                    env=os.environ.copy();env['NO_HASH']='1';env.pop('SML_SAVE_DUMP',None)
                    for j,args in enumerate(cases[:2 if land2 else 12]):
                        out=run([exe,*args,*([save,'--timing'] if land2 else [])],root,capture_output=True,text=True,env=env,timeout=60)
                        if land2:
                            assert save.read_bytes()==expected[j][1]
                            total+=float(out.stdout.strip().split('=')[1])
                        else:total+=float(re.search(r'CPU ([0-9.]+)s',out.stderr)[1])
                    results[mode].append(total);print(game,i,mode,total,flush=True)
            print(game,{k:(min(v),statistics.median(v),max(v)) for k,v in results.items()},flush=True)

if __name__=='__main__':main()
