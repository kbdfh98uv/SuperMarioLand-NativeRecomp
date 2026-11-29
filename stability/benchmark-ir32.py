#!/usr/bin/env python3
"""32-bit i486-targeted dynamic host instruction counts, not hardware cycle timings."""
import argparse
import os
from pathlib import Path
import re
import runpy
import shutil
import subprocess as sp
import tempfile
from ir32_calls import report_calls
from ir32_inline import make_header

ROOT=Path(__file__).resolve().parents[1]
REL=Path('recomp/supermarioland-recomp-main/gbrecomp/runtime')

def run(args,root,**kw):
    return sp.run([str(x) for x in args],cwd=root,check=True,**kw)

def synthetic(root,game,timer=False):
    # Build a disposable synthetic cartridge with ALU, HRAM, WRAM, and
    # branch traffic. Never overwrite local generated private inputs.
    size=524288 if game=='sml2' else 1048576
    rom=bytearray(size)
    rom[0x100:0x103]=bytes([0xc3,0x50,0x01])
    rom[0x143],rom[0x147],rom[0x148],rom[0x149]=(0,3,4,2) if game=='sml2' else (0xc0,0x1b,5,2)
    init=bytes([0x31,0xfe,0xff,0x21,0x00,0xc0,0x06,0x55,0x3e,0x23])
    if timer:init=init[:-2]+bytes([0x3e,0x05,0xe0,0x07])+init[-2:]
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
    names=events[1].split(); totals=list(map(int,summary[1].split()))
    values=dict(zip(names,totals+[0]*(len(names)-len(totals))))
    if values.get('Ir',0)<=0:raise ValueError(f'No dynamic instructions in {path}')
    for key in ('Bc','Bcm','Bi','Bim','I1mr','D1mr','D1mw'):
        if key not in values:raise ValueError(f'Missing event {key} in {path}')
    return values

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--game',choices=['sml2','sml2dx','both'],default='both')
    p.add_argument('--synthetic',action='store_true',help='Use isolated ROM-free 60-frame workloads; no private inputs required')
    p.add_argument('--runtime-variant',type=Path,help='Alternative gbrt.c, compiled with the same flags')
    p.add_argument('--function-report',action='store_true',help='Print exclusive costs per function for each phase')
    p.add_argument('--compiler',default=os.environ.get('CC','clang'),help='Clang by default, GCC optional for sensitivity comparison')
    p.add_argument('--cache-kib',type=int,choices=[4,8,16],default=8,help='Separate simulated I1 and D1 size (not a unified 486 cache)')
    p.add_argument('--trace-dir',type=Path,help='Optional local raw instruction/jump profiles and disassembly; never upload private profiles')
    p.add_argument('--pc-hist',action='store_true',help='Print interpreted PC histogram in separate counted build; requires --guest-count')
    p.add_argument('--guest-count',action='store_true',help='Separate instrumented guest-opcode count pass, never included in Ir')
    p.add_argument('--build-metrics',action='store_true',help='Report serial build-stage elapsed time and peak child RSS using GNU time')
    p.add_argument('--deadline-experiment',action='store_true',help='Compare conservative AOT deadline scheduling')
    p.add_argument('--timer-workload',action='store_true',help='Enable TIMA in synthetic cartridge')
    p.add_argument('--tick-experiment',action='store_true',help='Compare outlined RTC/DMA/speed and timer-edge paths')
    p.add_argument('--timer-workload',action='store_true',help='Enable TIMA at 16 T-cycle period in synthetic cartridge')
    p.add_argument('--inline-experiment',action='store_true',help='Compare AOT-only ALU and fixed RAM inline candidates against normal/LTO')
    a=p.parse_args()
    if a.timer_workload and not a.synthetic:p.error('--timer-workload requires --synthetic')
    if a.pc_hist and not a.guest_count:p.error('--pc-hist requires --guest-count')
    if a.build_metrics and not Path('/usr/bin/time').is_file():p.error('Install GNU time for --build-metrics')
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
            if a.synthetic:synthetic(root,game,a.timer_workload)
            g=R.parent.parent/('generated_'+game)
            flags=[a.compiler,'-m32','-march=i486','-mno-sse','-mno-sse2',
                '-fno-pic','-fno-pie','-ffreestanding','-fno-stack-protector','-fno-builtin','-ffunction-sections','-fdata-sections','-std=gnu11','-O2','-g','-DSML2','-DSML_TEST_HOOKS','-DSML_CALLGRIND',
                '-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS','-Irecomp','-Ibuild/vendor','-I'+str(R/'include')]
            if a.synthetic:flags+=['-DSML_SYNTHETIC_REPLAY','-DSML_REPLAY_FRAMES=60']
            if game=='sml2':flags+=['-DSML_MONO','-DGB_INDEXED_DMG']
            modes={'normal':(R/'src/gbrt.c',[]),'lto':(R/'src/gbrt.c',['-flto']),'small':(R/'src/gbrt.c',['-DSML_AOT_SMALL'])}
            if a.deadline_experiment:
                modes.pop('small')
                rewrite=runpy.run_path(str(ROOT/'stability/experiments/deadline-aot.py'))['rewrite']
                deadline_src=t/(game+'-deadline.c');deadline_src.write_text(rewrite((root/'aot'/f'{game}.c').read_text()))
                modes['deadline']=(R/'src/gbrt.c',[])
            if a.tick_experiment:
                modes.pop('small')
                generate=runpy.run_path(str(ROOT/'stability/experiments/tick-cold-path.py'))['candidate']
                for variant in ('cold','edge'):
                    rt=t/('tick-'+variant+'.c');rt.write_text(generate((R/'src/gbrt.c').read_text(),variant))
                    modes['tick-'+variant]=(rt,[])
            if a.inline_experiment:
                modes.pop('small')
                for name in ('inline-alu','inline-memory','inline-both'):modes[name]=(R/'src/gbrt.c',[])
                inline_header=t/'inline-helpers.h';make_header(R/'src/gbrt.c',inline_header)
            if a.runtime_variant:modes['runtime-variant']=(a.runtime_variant,[])
            expected=None;counts={};sizes={}
            crt=t/'crt-memory.o'
            run([*flags,'-I'+str(root/'win95'),'-c',root/'stability/ir32-crt.c','-o',crt],root)
            for name,(rt,extra) in modes.items():
                aot_source=deadline_src if name=='deadline' else root/'aot'/f'{game}.c'
                aot_extra=[]
                if name.startswith('inline-'):
                    aot_extra=['-include',inline_header]
                    if name in ('inline-alu','inline-both'):aot_extra+=['-DSML_INLINE_ALU']
                    if name in ('inline-memory','inline-both'):aot_extra+=['-DSML_INLINE_MEMORY']
                prefix=t/(game+'-'+name);obj=prefix.with_suffix('.o');ao=Path(str(prefix)+'-aot.o')
                exe=prefix;save=prefix.with_suffix('.sav')
                def build_stage(label,args):
                    if not a.build_metrics:run(args,root);return
                    report=t/'build-time.txt'
                    run(['/usr/bin/time','-f','elapsed_s=%e peak_child_rss_KiB=%M','-o',report,*args],root)
                    print(game,name,label,report.read_text().strip(),flush=True)
                link_sources=['stability/replay-land2.c','recomp/game.c','recomp/frame-audio.c',
                     'build/vendor/minigb_apu.c',g/'rom_rom.c',R/'src/hwtrace.c',R/'src/interpreter.c',R/'src/ppu.c']
                link_options=[*linkflags,'-no-pie','-Wl,--gc-sections,--wrap=memcpy,--wrap=memset,--wrap=memcmp']
                build_stage('runtime compile',[*flags,*extra,'-Dgb_interpret=gb_aot_execute','-c',rt,'-o',obj])
                build_stage('AOT compile',[*flags,*extra,'-c',aot_source,'-o',ao])
                build_stage('AOT compile',[*flags,*extra,*aot_extra,'-c',root/'aot'/f'{game}.c','-o',ao])
                build_stage('remaining sources + link',[*flags,*extra,*link_options,obj,ao,crt,*link_sources,'-o',exe])
                hdr=exe.read_bytes()[:20]
                assert hdr[:5]==b'\x7fELF\x01' and int.from_bytes(hdr[18:20],'little')==3,'Not ELF32 i386'
                assert int.from_bytes(hdr[16:18],'little')==2,'Not fixed-address ET_EXEC'
                sections=run(['size','-A',exe],root,capture_output=True,text=True).stdout
                text_size=int(re.search(r'^\.text\s+(\d+)',sections,re.M)[1]);sizes[name]=text_size
                symbols=run(['nm',exe],root,capture_output=True,text=True).stdout
                for symbol in ('__wrap_memcpy','__wrap_memset','__wrap_memcmp'):
                    if not any(line.split()[-2:]==['T',symbol] or line.split()[-2:]==['t',symbol] for line in symbols.splitlines()):raise ValueError('Missing project CRT symbol '+symbol)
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
                guest_total=0
                if a.guest_count:
                    counted=t/(prefix.name+'-counted');counted_aot=t/(prefix.name+'-counted.o')
                    # Never count host Ir with guest counter increments compiled in.
                    run([*flags,*extra,'-DGB_AOT_COUNT','-c',aot_source,'-o',counted_aot],root)
                    run([*flags,*extra,*aot_extra,'-DGB_AOT_COUNT','-c',root/'aot'/f'{game}.c','-o',counted_aot],root)
                    run([*flags,*extra,'-DGB_AOT_COUNT',*(['-DGB_INTERP_PC_HIST'] if a.pc_hist else []),*link_options,obj,counted_aot,crt,*link_sources,'-o',counted],root)
                    count_save=t/(prefix.name+'-counted.sav')
                    for j,phase in enumerate(('new','resume')):
                        result=run([counted,phase,count_save],root,capture_output=True,timeout=60)
                        if (result.stdout,count_save.read_bytes())!=expected[j]:raise SystemExit('Counted diagnostic replay mismatch')
                        match=re.search(rb'AOT hits=(\d+) misses=(\d+) interpreter_opcodes=(\d+)',result.stderr)
                        if not match:raise SystemExit('Missing guest counts')
                        hits,misses,interpreted=map(int,match.groups())
                        guest_total+=hits+interpreted
                        if a.pc_hist:
                            hist=re.findall(rb'^PC ([0-9a-f]{4}) (\d+)$',result.stderr,re.M)
                            if sum(int(n) for _,n in hist)!=interpreted:raise SystemExit('PC histogram sum mismatch')
                            print(game,name,phase,'interpreted PC histogram',[(pc.decode(),int(n)) for pc,n in hist],flush=True)
                        print(game,name,phase,'AOT hits',hits,'fallback entries',misses,'interpreter opcodes',interpreted,flush=True)
                    if not guest_total:raise SystemExit('No guest opcodes counted')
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
                    report_calls(dump,game,name,phase)
                    for k,v in count_dump(dump).items():count[k]=count.get(k,0)+v
                    if a.trace_dir:shutil.copyfile(dump,a.trace_dir/(prefix.name+'-'+phase+'.callgrind'))
                    if a.function_report:
                        print(game,name,phase,'exclusive function costs:',flush=True)
                        run(['callgrind_annotate','--inclusive=no','--threshold=100','--auto=no','--show=Ir',dump],root)
                counts[name]=count
                if a.guest_count:print(game,name,'host Ir per counted guest opcode',count['Ir']/guest_total,'guest opcode total',guest_total,flush=True)
                print(game,name,'events',count,'text bytes',text_size,'file bytes',exe.stat().st_size,flush=True)
            for name,value in counts.items():
                delta=100*(value['Ir']/counts['normal']['Ir']-1)
                qualifies=delta<=-5 and sizes[name]<=sizes['normal']*1.02 and value['I1mr']<=counts['normal']['I1mr']*1.05
                print(game,name,'Ir change (%)',delta,'screening threshold passed',qualifies,flush=True)
if __name__=='__main__':main()
