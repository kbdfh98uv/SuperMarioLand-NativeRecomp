#!/usr/bin/env python3
"""Compile and run native headless regression tests of the release CPU engine."""
import os
from pathlib import Path
import subprocess as sp
import tempfile

ROOT = Path(__file__).resolve().parent.parent
os.chdir(ROOT)
cc = os.environ.get('CC', 'clang')
r = Path('recomp/supermarioland-recomp-main/gbrecomp/runtime')
project = r.parent.parent
common = [cc, '-std=gnu11', '-O2', '-DGB_RECOMPILED_DISPATCH', '-DSML_TEST_HOOKS',
          '-DGB_AOT_COUNT', '-DAUDIO_SAMPLE_RATE=22050', '-DMINIGB_APU_AUDIO_FORMAT_S16SYS',
          '-Irecomp', '-Ibuild/vendor', f'-I{r}/include']
with tempfile.TemporaryDirectory() as d:
    t = Path(d)
    for game in ('mono', 'dx'):
        g = project / ('generated' if game == 'mono' else 'generated_dx')
        flags = common + [f'-I{g}'] + (['-DSML_MONO'] if game == 'mono' else [])
        objects = []
        for src in (g/'rom.c', r/'src/gbrt.c', Path(f'aot/{game}.c')):
            obj = t/(src.stem+'.o')
            extra = ['-Dgb_interpret=gb_aot_execute'] if src.stem in ('rom', 'gbrt') else []
            sp.run(flags + extra + ['-w', '-c', str(src), '-o', str(obj)], check=True)
            objects.append(str(obj))
        exe = t/game
        sp.run(flags + ['stability/coverage.c', 'recomp/game.c', 'recomp/frame-audio.c',
                        'build/vendor/minigb_apu.c', str(r/'src/ppu.c'), str(r/'src/hwtrace.c'),
                        str(r/'src/interpreter.c'), str(g/'rom_rom.c')] + objects + ['-o', str(exe)], check=True)
        refs = Path('stability/resultados/legacy')
        tests = [(str(i),) for i in (0,1)] if game == 'mono' else [('0',str(l),'650') for l in range(12)]
        # DX variant 8 was previously held out, with separate reference files.
        for args in tests:
            result = sp.run([str(exe),*args],check=True,capture_output=True,text=True,timeout=30)
            ref = refs / (f'mono{args[0]}.hash' if game=='mono' else f'{args[0]}-{args[1]}.hash')
            if result.stdout.strip() != ref.read_text().strip():
                raise SystemExit(f'Difference in {game} {args}:\n{result.stdout}\n{ref.read_text()}')
            print(game, *args, 'OK', flush=True)
        if game=='dx':
            for level in range(12):
                result=sp.run([str(exe),'8',str(level),'650'],check=True,capture_output=True,text=True,timeout=30)
                ref=Path(f'stability/resultados/independiente/hybrid-{level}.hash')
                if result.stdout.strip()!=ref.read_text().strip():
                    raise SystemExit(f'Difference in DX held-out level {level}')
                print('dx held-out',level,'OK',flush=True)
