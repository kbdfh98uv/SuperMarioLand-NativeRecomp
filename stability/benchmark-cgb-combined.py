#!/usr/bin/env python3
"""Disposable combined OAM/indexed-output experiment, including frontend smoke test."""
import argparse
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess as sp
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
R=Path('recomp/supermarioland-recomp-main/gbrecomp/runtime')
EX=ROOT/'stability/experiments'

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

def prepare(work,mode,synthetic):
    work.mkdir()
    ignore=['local','obj_*','__pycache__','*.trace','*.o','*.obj']
    if synthetic:ignore+=['generated*','mono.c','dx.c','sml2.c','sml2dx.c']
    for name in ('recomp','build','aot','stability','win95','linux','compilador'):
        shutil.copytree(ROOT/name,work/name,ignore=shutil.ignore_patterns(*ignore))
    shutil.copy2(ROOT/'preparar_roms.py',work/'preparar_roms.py')
    restore_pre_oam(work,EX/'oam-cache.patch')
    patches={'normal':[],'oam':['oam-cache.patch'],'hybrid':['cgb-indexed-hybrid.patch'],
             'combined':['cgb-indexed-hybrid.patch','cgb-hybrid-oam.patch']}
    for patch in patches[mode]:
        run(['git','apply','--check',EX/patch],work)
        run(['git','apply',EX/patch],work)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--self-test',action='store_true')
    p.add_argument('--win32',action='store_true',help='ROM-free synthetic Win32 builder/launch smoke test')
    p.add_argument('--game',choices=['dx','sml2dx','both'],default='both')
    p.add_argument('--runs',type=int,default=9)
    a=p.parse_args()
    if a.runs<3:p.error('At least three repetitions')
    cc=os.environ.get('CC','clang')
    with tempfile.TemporaryDirectory(prefix='sml-combined-') as td:
        t=Path(td);modes=('normal','oam','hybrid','combined')
        prepare(t/'combined','combined',a.self_test or a.win32)
        if a.win32:
            run([sys.executable,'stability/test-win32-build.py'],t/'combined')
            return
        flags=[cc,'-O2','-std=gnu11','-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS','-Irecomp','-Ibuild/vendor','-I'+str(R/'include')]
        common=['recomp/game.c','recomp/frame-audio.c','build/vendor/minigb_apu.c',R/'src/ppu.c',R/'src/interpreter.c',R/'src/hwtrace.c']
        run([*flags,'-DSML_PPU_TEST','-DDX_EXTERNAL_ROM','stability/test-ppu-spans.c',*common,R/'src/gbrt.c','-o',t/'test'],t/'combined')
        run([t/'test'],t/'combined')
        if a.self_test:return
        for mode in modes[:-1]:prepare(t/mode,mode,False)
        for ed in ('sml2dx','dx') if a.game=='both' else (a.game,):
            land2=ed=='sml2dx';g=R.parent.parent/('generated_'+ed)
            f=flags+['-DSML_TEST_HOOKS','-DSML2' if land2 else '-DGB_RECOMPILED_DISPATCH','-I'+str(g)]
            cases=[('new',),('resume',)] if land2 else [(str(v),str(l),'650') for v in (0,8) for l in range(12)]
            expected=[]
            for mode in modes:
                work=t/mode;exe=t/(ed+'-'+mode);save=exe.with_suffix('.sav');objects=[]
                for src,opt,alias in [(R/'src/gbrt.c','-O2',True),(Path('aot')/(ed+'.c'),'-O2',False)]+([] if land2 else [(g/'rom.c','-Os',True)]):
                    obj=t/(exe.name+'-'+src.stem+'.o')
                    run([*f,opt,*(['-Dgb_interpret=gb_aot_execute'] if alias else []),'-w','-c',src,'-o',obj],work);objects.append(obj)
                run([*f,*objects,'stability/replay-land2.c' if land2 else 'stability/coverage.c',*common,g/'rom_rom.c','-o',exe],work)
                for j,args in enumerate(cases):
                    env=os.environ.copy();env['SML_SAVE_DUMP']=str(save);env.pop('NO_HASH',None)
                    out=run([exe,*args,*([save] if land2 else [])],work,capture_output=True,env=env,timeout=60)
                    actual=(out.stdout,save.read_bytes())
                    if mode=='normal':
                        if not land2:
                            ref=ROOT/('stability/resultados/legacy/0-'+args[1]+'.hash' if args[0]=='0' else 'stability/resultados/independiente/hybrid-'+args[1]+'.hash')
                            assert out.stdout.strip()==ref.read_bytes().strip()
                        expected.append(actual)
                    else:assert actual==expected[j],(ed,mode,args)
                print(ed,mode,'all hash/SRAM OK',exe.stat().st_size,flush=True)
            results={mode:[] for mode in modes}
            for i in range(a.runs):
                for mode in modes[i%4:]+modes[:i%4]:
                    exe=t/(ed+'-'+mode);save=exe.with_suffix('.sav');total=0
                    env=os.environ.copy();env['NO_HASH']='1';env.pop('SML_SAVE_DUMP',None)
                    for j,args in enumerate(cases[:2 if land2 else 12]):
                        out=run([exe,*args,*([save,'--timing'] if land2 else [])],t/mode,capture_output=True,text=True,env=env,timeout=60)
                        if land2:
                            assert save.read_bytes()==expected[j][1]
                            total+=float(out.stdout.strip().split('=')[1])
                        else:total+=float(re.search(r'CPU ([0-9.]+)s',out.stderr)[1])
                    results[mode].append(total);print(ed,i,mode,total,flush=True)
            print(ed,{k:(min(v),statistics.median(v),max(v)) for k,v in results.items()},flush=True)
if __name__=='__main__':main()
