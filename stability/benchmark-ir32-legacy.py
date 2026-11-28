#!/usr/bin/env python3
"""Historical GCC proxy reproduction, with exclusive function reports. Not the current acceptance benchmark."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess as sp
import tempfile
from ir32_calls import report_calls

ROOT=Path(__file__).resolve().parents[1]
REL=Path('recomp/supermarioland-recomp-main/gbrecomp/runtime')

def run(args,root,**kw):
    return sp.run([str(x) for x in args],cwd=root,check=True,**kw)

def synthetic(root,game):
    # Build a disposable synthetic cartridge with ALU, HRAM, WRAM, and
    # branch traffic. Never overwrite local generated private inputs.
    size=524288 if game=='sml2' else 1048576
    rom=bytearray(size)
    rom[0x100:0x103]=bytes([0xc3,0x50,0x01])
    rom[0x143],rom[0x147],rom[0x148],rom[0x149]=(0,3,4,2) if game=='sml2' else (0xc0,0x1b,5,2)
    init=bytes([0x31,0xfe,0xff,0x21,0x00,0xc0,0x06,0x55,0x3e,0x23])
    loop=bytes([0x80,0x3c,0xfe,0x42,0x77,0x7e,0xe0,0x80,0xf0,0x80,0x04])
    code=init+loop+bytes([0x18,(-len(loop)-2)&255])
    rom[0x150:0x150+len(code)]=code
    g=root/REL.parent.parent/('generated_'+game)
    g.mkdir(parents=True,exist_ok=True)
    (g/'rom_rom.c').write_text('#include <stdint.h>\n#include <stddef.h>\nconst uint8_t rom_data[]={\n'+
        '\n'.join(','.join(f'0x{x:02x}' for x in rom[i:i+32])+',' for i in range(0,len(rom),32))+
        '\n};\nconst size_t rom_size=sizeof rom_data;\n')
    run([os.sys.executable,root/'aot/generate.py',root/'aot'/f'{game}.c'],root)

def count_dump(path):
    # A client-request dump contains only the instrumented frame region.
    data=path.read_text()
    events=re.search(r'^events:\s+(.+)$',data,re.M)
    summary=re.search(r'^summary:\s+(.+)$',data,re.M)
    if not events or not summary:raise ValueError(f'Incomplete Callgrind dump: {path}')
    values=dict(zip(events[1].split(),map(int,summary[1].split())))
    if values.get('Ir',0)<=0:raise ValueError(f'No dynamic instructions in {path}')
    return values['Ir']

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--game',choices=['sml2','sml2dx','both'],default='both')
    p.add_argument('--synthetic',action='store_true',help='Use isolated ROM-free 60-frame workloads; no private inputs required')
    p.add_argument('--runtime-variant',type=Path,help='Alternative gbrt.c, compiled with the same flags')
    a=p.parse_args()
    if not shutil.which('valgrind'):p.error('Install valgrind and the 32-bit C runtime/debug symbols first.')
    if a.runtime_variant:a.runtime_variant=a.runtime_variant.resolve()
    cc=os.environ.get('CC','gcc')
    print(run([cc,'--version'],ROOT,capture_output=True,text=True).stdout.splitlines()[0],flush=True)
    macros=run([cc,'-m32','-march=i486','-fno-pie','-dM','-E','-x','c','/dev/null'],ROOT,capture_output=True,text=True).stdout
    print('PIC/PIE predefined macros:',[l for l in macros.splitlines() if re.match(r'^#define __(?:PIC|PIE|pic|pie)__ ',l)],flush=True)
    with tempfile.TemporaryDirectory(prefix='sml-ir32-') as td:
        t=Path(td);root=ROOT
        if a.synthetic:
            root=t/'source';root.mkdir()
            for name in ('recomp','build','aot','stability'):
                shutil.copytree(ROOT/name,root/name,ignore=shutil.ignore_patterns('generated*','local','__pycache__','*.trace','mono.c','dx.c','sml2.c','sml2dx.c'))
        R=root/REL
        for game in ('sml2','sml2dx') if a.game=='both' else (a.game,):
            if a.synthetic:synthetic(root,game)
            g=R.parent.parent/('generated_'+game)
            flags=[os.environ.get('CC','gcc'),'-m32','-march=i486','-mno-sse','-mno-sse2',
                '-fno-pie','-fno-builtin','-std=gnu11','-O2','-g','-DSML2','-DSML_TEST_HOOKS','-DSML_CALLGRIND',
                '-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS','-Irecomp','-Ibuild/vendor','-I'+str(R/'include')]
            if a.synthetic:flags+=['-DSML_SYNTHETIC_REPLAY','-DSML_REPLAY_FRAMES=60']
            if game=='sml2':flags+=['-DSML_MONO','-DGB_INDEXED_DMG']
            modes={'normal':(R/'src/gbrt.c',[]),'lto':(R/'src/gbrt.c',['-flto']),'small':(R/'src/gbrt.c',['-DSML_AOT_SMALL'])}
            if a.runtime_variant:modes['runtime-variant']=(a.runtime_variant,[])
            expected=None;counts={}
            for name,(rt,extra) in modes.items():
                prefix=t/(game+'-'+name);obj=prefix.with_suffix('.o');ao=Path(str(prefix)+'-aot.o')
                exe=prefix;save=prefix.with_suffix('.sav')
                run([*flags,*extra,'-Dgb_interpret=gb_aot_execute','-c',rt,'-o',obj],root)
                run([*flags,*extra,'-c',root/'aot'/f'{game}.c','-o',ao],root)
                run([*flags,*extra,'-no-pie',obj,ao,'stability/replay-land2.c','recomp/game.c','recomp/frame-audio.c',
                     'build/vendor/minigb_apu.c',g/'rom_rom.c',R/'src/hwtrace.c',R/'src/interpreter.c',R/'src/ppu.c','-o',exe],root)
                hdr=exe.read_bytes()[:20]
                assert hdr[:5]==b'\x7fELF\x01' and int.from_bytes(hdr[18:20],'little')==3,'Not ELF32 i386'
                actual=[]
                for phase in ('new','resume'):
                    result=run([exe,phase,save],root,capture_output=True,timeout=60)
                    assert len(result.stdout.splitlines())==(60 if a.synthetic else 1500)
                    actual.append((result.stdout,save.read_bytes()))
                if expected is None:expected=actual
                if actual!=expected:raise SystemExit(f'{game}/{name}: video/audio/SRAM mismatch')
                count=0
                for j,phase in enumerate(('new','resume')):
                    log=Path(str(prefix)+'-'+phase+'.callgrind')
                    result=run(['valgrind','--tool=callgrind','--instr-atstart=no','--error-exitcode=99',
                        '--callgrind-out-file='+str(log),exe,phase,save,'--timing'],root,
                        capture_output=True,text=True,timeout=300)
                    if save.read_bytes()!=expected[j][1]:raise SystemExit('Timed SRAM mismatch')
                    dump=Path(str(log)+'.1')
                    report_calls(dump,game,name,phase)
                    count+=count_dump(dump)
                    if name in ('normal','lto'):
                        print(game,name,phase,'exclusive function costs:',flush=True)
                        run(['callgrind_annotate','--inclusive=no','--threshold=100','--auto=no','--show=Ir',dump],root)
                counts[name]=count
                print(game,name,'Ir',count,'bytes',exe.stat().st_size,flush=True)
            for name,value in counts.items():print(game,name,'Ir change (%)',100*(value/counts['normal']-1),flush=True)
if __name__=='__main__':main()
