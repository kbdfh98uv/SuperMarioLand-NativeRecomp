#!/usr/bin/env python3
"""Compare two PPU implementations on the exact same local Land 2 DX replay."""
import argparse
import os
from pathlib import Path
import statistics
import subprocess as sp
import tempfile
import time

ROOT=Path(__file__).resolve().parents[1]
R=Path('recomp/supermarioland-recomp-main/gbrecomp/runtime')
G=R.parent.parent/'generated_sml2dx'

def main():
    p=argparse.ArgumentParser(description=__doc__)
    source=p.add_mutually_exclusive_group(required=True)
    source.add_argument('--baseline-ref',help='Git revision containing original ppu.c')
    source.add_argument('--baseline-file',type=Path,help='Original ppu.c from an archived source tree')
    p.add_argument('--runs',type=int,default=7)
    a=p.parse_args()
    if a.runs<3: p.error('At least three alternating repetitions are required')
    flags=[os.environ.get('CC','cc'),'-O2','-std=gnu11','-DSML2','-DSML_TEST_HOOKS',
           '-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS',
           '-Irecomp','-Ibuild/vendor','-I'+str(R/'include')]
    if not (ROOT/'aot/sml2dx.c').is_file():
        p.error('Prepare the private Land 2 DX inputs first: python preparar_roms.py --game sml2dx')
    def run(args,**kwargs):
        return sp.run(args,cwd=ROOT,check=True,**kwargs)
    with tempfile.TemporaryDirectory() as td:
        t=Path(td)
        old=t/'old_ppu.c'
        old.write_bytes(a.baseline_file.read_bytes() if a.baseline_file else
                        run(['git','show',a.baseline_ref+':'+str(R/'src/ppu.c')],capture_output=True).stdout)
        run([*flags,'-Dgb_interpret=gb_aot_execute','-c',R/'src/gbrt.c','-o',t/'runtime.o'])
        run([*flags,'-c','aot/sml2dx.c','-o',t/'aot.o'])
        common=[t/'runtime.o',t/'aot.o','stability/replay-land2.c','recomp/game.c',
                'recomp/frame-audio.c','build/vendor/minigb_apu.c',G/'rom_rom.c',
                R/'src/hwtrace.c',R/'src/interpreter.c']
        for name,ppu in [('old',old),('new',R/'src/ppu.c')]:
            run([*flags,*common,ppu,'-o',t/name])
        results={k:[] for k in ('old','new')}
        expected=None
        for iteration in range(a.runs):
            for name in (('old','new') if iteration%2==0 else ('new','old')):
                save=t/(name+'.sav')
                start=time.perf_counter()
                hashes=[]
                for phase in ('new','resume'):
                    result=run([t/name,phase,save],capture_output=True,timeout=45)
                    hashes.append((result.stdout,save.read_bytes()))
                elapsed=time.perf_counter()-start
                if expected is None: expected=hashes
                if hashes!=expected: raise SystemExit(f'REGRESSION: {name} run {iteration}')
                results[name].append(elapsed)
                print(iteration+1,name,f'{elapsed:.6f} s',flush=True)
        med={k:statistics.median(v) for k,v in results.items()}
        print(f"Median old: {med['old']:.6f} s; new: {med['new']:.6f} s")
        print(f"Elapsed-time reduction: {100*(1-med['new']/med['old']):.2f}%")
        print('All video/audio hash lines and SRAM bytes matched.')
if __name__=='__main__':
    main()
