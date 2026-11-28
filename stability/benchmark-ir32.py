#!/usr/bin/env python3
"""32-bit i486-targeted dynamic host instruction counts, not hardware cycle timings."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess as sp
import tempfile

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
    for key in ('Bc','Bcm','Bi','Bim','I1mr','D1mr','D1mw'):
        if key not in values:raise ValueError(f'Missing event {key} in {path}')
    return values

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--game',choices=['sml2','sml2dx','both'],default='both')
    p.add_argument('--synthetic',action='store_true',help='Use isolated ROM-free 60-frame workloads; no private inputs required')
    p.add_argument('--runtime-variant',type=Path,help='Alternative gbrt.c, compiled with the same flags')
    p.add_argument('--compiler',default=os.environ.get('CC','clang'),help='Clang by default, GCC optional for sensitivity comparison')
    p.add_argument('--cache-kib',type=int,choices=[4,8,16],default=8,help='Separate simulated I1 and D1 size (not a unified 486 cache)')
    p.add_argument('--trace-dir',type=Path,help='Optional local raw instruction/jump profiles and disassembly; never upload private profiles')
    a=p.parse_args()
    if not shutil.which('valgrind'):p.error('Install valgrind and the 32-bit C runtime/debug symbols first.')
    if a.runtime_variant:a.runtime_variant=a.runtime_variant.resolve()
    if a.trace_dir:
        a.trace_dir=a.trace_dir.resolve();a.trace_dir.mkdir(parents=True,exist_ok=True)
    compiler=run([a.compiler,'--version'],ROOT,capture_output=True,text=True).stdout.splitlines()[0]
    print('Compiler:',compiler,'I1/D1 each KiB:',a.cache_kib,flush=True)
    clang='clang' in compiler.lower()
    linkflags=['-fuse-ld=lld'] if clang else []
    with tempfile.TemporaryDirectory(prefix='sml-ir32-') as td:
        t=Path(td);root=ROOT
        if a.synthetic:
            root=t/'source';root.mkdir()
            for name in ('recomp','build','aot','stability','win95'):
                shutil.copytree(ROOT/name,root/name,ignore=shutil.ignore_patterns('generated*','local','__pycache__','*.trace','mono.c','dx.c','sml2.c','sml2dx.c'))
        R=root/REL
        for game in ('sml2','sml2dx') if a.game=='both' else (a.game,):
            if a.synthetic:synthetic(root,game)
            g=R.parent.parent/('generated_'+game)
            flags=[a.compiler,'-m32','-march=i486','-mno-sse','-mno-sse2',
                '-fno-pic','-fno-pie','-ffreestanding','-fno-stack-protector','-fno-builtin','-ffunction-sections','-fdata-sections','-std=gnu11','-O2','-g','-DSML2','-DSML_TEST_HOOKS','-DSML_CALLGRIND',
                '-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS','-Irecomp','-Ibuild/vendor','-I'+str(R/'include')]
            if a.synthetic:flags+=['-DSML_SYNTHETIC_REPLAY','-DSML_REPLAY_FRAMES=60']
            if game=='sml2':flags+=['-DSML_MONO','-DGB_INDEXED_DMG']
            modes={'normal':(R/'src/gbrt.c',[]),'lto':(R/'src/gbrt.c',['-flto']),'small':(R/'src/gbrt.c',['-DSML_AOT_SMALL'])}
            if a.runtime_variant:modes['runtime-variant']=(a.runtime_variant,[])
            expected=None;counts={};sizes={}
            crt=t/'crt-memory.o'
            run([*flags,'-I'+str(root/'win95'),'-c',root/'stability/ir32-crt.c','-o',crt],root)
            for name,(rt,extra) in modes.items():
                prefix=t/(game+'-'+name);obj=prefix.with_suffix('.o');ao=Path(str(prefix)+'-aot.o')
                exe=prefix;save=prefix.with_suffix('.sav')
                run([*flags,*extra,'-Dgb_interpret=gb_aot_execute','-c',rt,'-o',obj],root)
                run([*flags,*extra,'-c',root/'aot'/f'{game}.c','-o',ao],root)
                run([*flags,*extra,*linkflags,'-no-pie','-Wl,--gc-sections,--wrap=memcpy,--wrap=memset,--wrap=memcmp',obj,ao,crt,'stability/replay-land2.c','recomp/game.c','recomp/frame-audio.c',
                     'build/vendor/minigb_apu.c',g/'rom_rom.c',R/'src/hwtrace.c',R/'src/interpreter.c',R/'src/ppu.c','-o',exe],root)
                hdr=exe.read_bytes()[:20]
                assert hdr[:5]==b'\x7fELF\x01' and int.from_bytes(hdr[18:20],'little')==3,'Not ELF32 i386'
                assert int.from_bytes(hdr[16:18],'little')==2,'Not fixed-address ET_EXEC'
                sections=run(['size','-A',exe],root,capture_output=True,text=True).stdout
                text_size=int(re.search(r'^\.text\s+(\d+)',sections,re.M)[1]);sizes[name]=text_size
                symbols=run(['nm',exe],root,capture_output=True,text=True).stdout
                for symbol in ('__wrap_memcpy','__wrap_memset','__wrap_memcmp'):
                    if not re.search(r'\b[Tt]\s+'+symbol+r'
                for phase in ('new','resume'):
                    result=run([exe,phase,save],root,capture_output=True,timeout=60)
                    assert len(result.stdout.splitlines())==(60 if a.synthetic else 1500)
                    actual.append((result.stdout,save.read_bytes()))
                if expected is None:expected=actual
                if actual!=expected:raise SystemExit(f'{game}/{name}: video/audio/SRAM mismatch')
                count={}
                for j,phase in enumerate(('new','resume')):
                    log=Path(str(prefix)+'-'+phase+'.callgrind')
                    result=run(['valgrind','--tool=callgrind','--instr-atstart=no','--error-exitcode=99',
                        '--cache-sim=yes','--branch-sim=yes',f'--I1={a.cache_kib*1024},4,16',f'--D1={a.cache_kib*1024},4,16','--LL=262144,4,16',
                        *(['--dump-instr=yes','--collect-jumps=yes','--compress-pos=no','--compress-strings=no'] if a.trace_dir else []),
                        '--callgrind-out-file='+str(log),exe,phase,save,'--timing'],root,
                        capture_output=True,text=True,timeout=300)
                    if save.read_bytes()!=expected[j][1]:raise SystemExit('Timed SRAM mismatch')
                    dump=Path(str(log)+'.1')
                    for k,v in count_dump(dump).items():count[k]=count.get(k,0)+v
                    if a.trace_dir:shutil.copyfile(dump,a.trace_dir/(prefix.name+'-'+phase+'.callgrind'))
                counts[name]=count
                print(game,name,'events',count,'text bytes',text_size,'file bytes',exe.stat().st_size,flush=True)
            for name,value in counts.items():
                delta=100*(value['Ir']/counts['normal']['Ir']-1)
                # Synthetic success merely nominates a candidate for real-input measurement.
                qualifies=delta<=-5 and sizes[name]<=sizes['normal'] and value['I1mr']<=counts['normal']['I1mr']*1.05
                print(game,name,'Ir change (%)',delta,'screening threshold passed',qualifies,flush=True)
if __name__=='__main__':main()
,symbols,re.M):raise ValueError('Missing project CRT symbol '+symbol)
                if a.trace_dir:
                    with (a.trace_dir/(prefix.name+'.asm')).open('w') as asm:
                        run(['objdump','-d','--no-show-raw-insn',exe],root,stdout=asm)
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
                    count+=count_dump(Path(str(log)+'.1'))
                counts[name]=count
                print(game,name,'Ir',count,'bytes',exe.stat().st_size,flush=True)
            for name,value in counts.items():print(game,name,'Ir change (%)',100*(value/counts['normal']-1),flush=True)
if __name__=='__main__':main()
