#!/usr/bin/env python3
"""Build Win32 x86/i486 with classic system libraries. No SDL or external CRT."""
from pathlib import Path
import subprocess as sp, os, collections, argparse, hashlib, json, re, sys
from concurrent.futures import ThreadPoolExecutor
root=Path(__file__).resolve().parent.parent
editions=json.loads((root/'compilador/ediciones.json').read_text(encoding='utf-8'))
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--game',choices=[*editions,'both','all','selector'],default='both')
p.add_argument('--jobs',type=int,choices=range(1,5),default=4,help='Parallel compiler processes (1-4)')
p.add_argument('--out-dir',type=Path,default=root,help='Directory for finished executables')
p.add_argument('--lto',action='store_true',help='Experimental link-time optimization; keep default build unchanged')
p.add_argument('--small-aot',action='store_true',help='Optional lower-memory native-handler profile (all editions)')
a=p.parse_args()
a.out_dir=a.out_dir.resolve();a.out_dir.mkdir(parents=True,exist_ok=True)
if a.game in ('both','all'):
 for game in (tuple(editions) if a.game=='all' else ('mono','dx')):
  sp.run([sys.executable, __file__, '--game', game, '--jobs', str(a.jobs), '--out-dir', str(a.out_dir), *(['--lto'] if a.lto else []), *(['--small-aot'] if a.small_aot else [])],check=True)
 raise SystemExit(0)
mono=a.game in ('mono','sml2')
w=root/'win95';out=w/('obj_'+a.game+'_aot'+('_lto' if a.lto else '')+('_small' if a.small_aot else ''));out.mkdir(exist_ok=True)
clang=os.environ.get('CLANG','clang');link=os.environ.get('LLD_LINK','lld-link')
imports=collections.defaultdict(list);decl=[]
for line in (w/'apis.txt').read_text().splitlines():
 dll,ret,name,args=line.split('|');n=0 if args=='void' else len(args.split(','))*4
 imports[dll].append(f'_{name}@{n} == {name}');decl.append(f'IMP {ret} WINAPI {name}({args});')
(out/'api.h').write_text('\n'.join(decl)+'\n')
libs=[]
for dll,names in imports.items():
 d=out/(dll+'.def');lib=out/(dll+'.lib');d.write_text('LIBRARY '+dll.upper()+'.DLL\nEXPORTS\n'+'\n'.join(names)+'\n');sp.run([link,'/lib',f'/def:{d}','/machine:x86',f'/out:{lib}'],check=True);libs.append(str(lib))
flags=['-target','i686-w64-windows-gnu','-march=i486','-mno-sse','-mno-sse2','-ffreestanding','-fno-stack-protector','-mno-stack-arg-probe','-fno-builtin','-ffunction-sections','-fdata-sections','-std=gnu11',f'-I{out}',f'-I{w}/include']
def compile(f,extra=(),suffix=''):
 o=out/(f.stem+suffix+'.obj');print('Compiling',f.name,suffix,flush=True)
 # Keep the freestanding CRT native so backend-generated helpers remain available.
 lto=['-flto'] if a.lto and f.name!='crt.c' else []
 sp.run([clang,*flags,*extra,*lto,'-Os' if f.name=='rom.c' else '-O2','-c',str(f),'-o',str(o)],check=True);return str(o)
if a.game=='selector':
 header=out/'ediciones.h'
 rows=[f'    {{{json.dumps(ed["label"])}, {json.dumps(ed["exe"])}}},' for ed in editions.values()]
 header.write_text('static const struct { const char *label, *exe; } editions[] = {\n'+'\n'.join(rows)+'\n};\n',encoding='ascii')
 objs=[compile(w/'selector.c'),compile(w/'crt.c')]
 name='Coleccion'
else:
 r=root/'recomp';project=r/'supermarioland-recomp-main';runtime=project/'gbrecomp/runtime';g=project/('generated' if a.game=='mono' else 'generated_'+a.game);vendor=root/'build/vendor'
 rom=bytes(int(m[1],16) for m in re.finditer(r'0x([0-9a-fA-F]{2})\b',(g/'rom_rom.c').read_text()))
 digest=hashlib.sha256(rom).hexdigest()
 if f'ROM SHA256: {digest}' not in (root/'aot'/f'{a.game}.c').read_text():
  raise SystemExit('AOT profile does not match embedded ROM; regenerate the AOT profile before building')
 files=[g/'rom.c',g/'rom_rom.c']+[r/'game.c',r/'frame-audio.c',r/'pcm.c',w/'frontend.c',vendor/'minigb_apu.c',*(runtime/'src'/x for x in ('gbrt.c','ppu.c','hwtrace.c')),w/'crt.c']
 flags+=['-DSML_WIN_PROFILE','-DAUDIO_SAMPLE_RATE=22050','-DMINIGB_APU_AUDIO_FORMAT_S16SYS',*(f'-I{x}' for x in (r,vendor,runtime/'include',g))]
 if mono:flags+=['-DSML_MONO','-DGB_INDEXED_DMG']
 if a.game in ('sml2','sml2dx'):
  # The entire immutable ROM is already translated by the address-indexed AOT.
  # Use that dispatch directly, including after bank changes and interrupts.
  files.remove(g/'rom.c')
  flags+=['-DSML2']
 else:
  flags+=['-DGB_RECOMPILED_DISPATCH']
 if a.small_aot:flags+=['-DSML_AOT_SMALL']
 def common(f):return compile(f,['-Dgb_interpret=gb_aot_execute'] if f.name in ('rom.c','gbrt.c') else [])
 with ThreadPoolExecutor(max_workers=a.jobs) as pool: objs=list(pool.map(common,files))
 objs+=[compile(root/'aot'/f'{a.game}.c',suffix='_hybrid'),compile(runtime/'src/interpreter.c')]
 name=Path(editions[a.game]['exe']).stem
exe=a.out_dir/(name+'.exe');temporary=out/(name+'.link.exe')
print('Linking',name,flush=True)
sp.run([link,'/entry:entry','/subsystem:windows,4.0','/osversion:4.0','/machine:x86','/nodefaultlib','/safeseh:no','/dynamicbase:no','/nxcompat:no','/tsaware:no','/opt:ref','/opt:icf','/timestamp:0',f'/out:{temporary}',*objs,*libs],check=True)
# Publish only a successfully linked executable; retain the previous build on failure.
import shutil
staging=exe.with_suffix('.exe.tmp')
try:
 shutil.copyfile(temporary, staging);os.replace(staging,exe)
finally:
 if staging.exists():staging.unlink()
print(exe,hashlib.sha256(exe.read_bytes()).hexdigest(),flush=True)
