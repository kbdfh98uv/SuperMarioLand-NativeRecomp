#!/usr/bin/env python3
"""Build locally supplied editions for native Linux X11/ALSA."""
import argparse
from pathlib import Path
import hashlib
import os
import re
import shlex
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = Path(__file__).resolve().parents[1]
NAMES = {'mono': 'SuperMarioLand', 'dx': 'SuperMarioLandDX',
         'sml2': 'SuperMarioLand2', 'sml2dx': 'SuperMarioLand2DX'}

def run(args):
    subprocess.run([str(a) for a in args], cwd=ROOT, check=True)

def build(game, out, jobs, no_audio=False, lto=False, small_aot=False):
    cc = os.environ.get('CC', 'cc')
    r = ROOT/'recomp'
    project = r/'supermarioland-recomp-main'
    rt = project/'gbrecomp/runtime'
    g = project/('generated' if game == 'mono' else 'generated_'+game)
    vendor = ROOT/'build/vendor'
    aot = ROOT/'aot'/f'{game}.c'
    rom = bytes(int(m[1],16) for m in re.finditer(r'0x([0-9a-fA-F]{2})\b',(g/'rom_rom.c').read_text()))
    if f'ROM SHA256: {hashlib.sha256(rom).hexdigest()}' not in aot.read_text():
        raise ValueError('AOT and embedded ROM do not match')
    pc = lambda *args: shlex.split(subprocess.check_output(['pkg-config', *args, 'x11', *([] if no_audio else ['alsa'])], text=True))
    flags = [cc, '-std=gnu11', '-O2', '-ffunction-sections', '-fdata-sections',
             '-DAUDIO_SAMPLE_RATE=22050', '-DMINIGB_APU_AUDIO_FORMAT_S16SYS',
             *['-I'+str(p) for p in (r,rt/'include',g,vendor,ROOT/'win95')], *pc('--cflags')]
    if lto: flags += ['-flto']
    if no_audio: flags += ['-DSML_NO_AUDIO']
    if game in ('mono','sml2'): flags += ['-DSML_MONO','-DGB_INDEXED_DMG']
    if game in ('sml2','sml2dx'):
        flags += ['-DSML2']
        if small_aot: flags += ['-DSML_AOT_SMALL']
    else: flags += ['-DGB_RECOMPILED_DISPATCH']
    files = [g/'rom_rom.c',r/'game.c',r/'frame-audio.c',r/'pcm.c',ROOT/'linux/frontend.c',
             vendor/'minigb_apu.c',*(rt/'src'/p for p in ('gbrt.c','ppu.c','hwtrace.c','interpreter.c')),aot]
    if game in ('mono','dx'): files.append(g/'rom.c')
    with tempfile.TemporaryDirectory(prefix='sml-linux-',dir=out) as tmp:
        tmp=Path(tmp)
        def compile_file(item):
            i,src=item
            obj=tmp/f'{i}.o'
            extra=['-Dgb_interpret=gb_aot_execute'] if src.name in ('rom.c','gbrt.c') else []
            run([*flags,*extra,'-c',src,'-o',obj])
            return obj
        with ThreadPoolExecutor(max_workers=jobs) as pool: objects=list(pool.map(compile_file,enumerate(files)))
        exe=tmp/NAMES[game]
        run([cc,*(['-flto'] if lto else []),*objects,'-Wl,--gc-sections',*pc('--libs'),'-o',exe])
        os.replace(exe,out/NAMES[game])
    print(out/NAMES[game],flush=True)

def build_selector(out):
    cc=os.environ.get('CC','cc')
    flags=shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','x11'],text=True))
    with tempfile.TemporaryDirectory(prefix='sml-selector-',dir=out) as temp:
        exe=Path(temp)/'Coleccion'
        run([cc,'-std=c11','-O2',ROOT/'linux/selector.c',*flags,'-o',exe])
        os.replace(exe,out/'Coleccion')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--game',choices=[*NAMES,'all','both','selector'],default='all')
    p.add_argument('--jobs',type=int,choices=range(1,5),default=2)
    p.add_argument('--out-dir',type=Path,default=ROOT/'salida-linux')
    p.add_argument('--small-aot',action='store_true',help='Optional lower-memory native-handler profile for Land 2 editions')
    p.add_argument('--lto',action='store_true',help='Experimental link-time optimization')
    p.add_argument('--no-audio',action='store_true',help='Build silent frontend without ALSA development files')
    p.add_argument('--generated',action='store_true',help='Use existing generated inputs (CI/internal)')
    a=p.parse_args()
    out=a.out_dir.resolve();out.mkdir(parents=True,exist_ok=True)
    if a.game=='selector':
        build_selector(out)
        return
    if not a.generated: run([sys.executable,ROOT/'preparar_roms.py','--game',a.game])
    for game in (tuple(NAMES) if a.game=='all' else ('mono','dx') if a.game=='both' else (a.game,)):
        build(game,out,a.jobs,a.no_audio,a.lto,a.small_aot)
    build_selector(out)
if __name__=='__main__':
    main()
