"""Compare Land 2 release AOT with the interpreter on two private local cartridges."""
import os
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT/'recomp/supermarioland-recomp-main'
RUNTIME = PROJECT/'gbrecomp/runtime'
CC = os.environ.get('CC', 'cc')

def run(args, **kwargs):
    return subprocess.run(args, cwd=ROOT, check=True, **kwargs)

def replay(game, temp, aot):
    generated = PROJECT/('generated_' + game)
    flags = [CC, '-O2', '-std=gnu11', '-DSML2', '-DSML_TEST_HOOKS', '-DAUDIO_SAMPLE_RATE=22050',
             '-DMINIGB_APU_AUDIO_FORMAT_S16SYS', '-Irecomp', '-Ibuild/vendor', '-I'+str(RUNTIME/'include')]
    if game == 'sml2':
        flags.extend(['-DSML_MONO', '-DGB_INDEXED_DMG'])
    rt = RUNTIME/'src/gbrt.c'
    objects = [rt]
    if aot:
        objects = [temp/'runtime.o', temp/'aot.o']
        run([*flags, '-Dgb_interpret=gb_aot_execute', '-c', rt, '-o', objects[0]])
        run([*flags, '-c', ROOT/'aot'/f'{game}.c', '-o', objects[1]])
    exe = temp/'replay'
    run([*flags, *objects, 'stability/replay-land2.c', 'recomp/game.c', 'recomp/frame-audio.c',
         'build/vendor/minigb_apu.c', generated/'rom_rom.c',
         *(RUNTIME/'src'/f for f in ('ppu.c','hwtrace.c','interpreter.c')), '-o', exe])
    save = temp/('aot.sav' if aot else 'reference.sav')
    snapshots = []
    for phase in ('new', 'resume'):
        result = run([exe, phase, save], capture_output=True, timeout=45)
        snapshots.append((result.stdout, save.read_bytes()))
    assert any(snapshots[0][1])
    return snapshots

if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        for game in ('sml2','sml2dx'):
            reference = replay(game, Path(tmp), False)
            actual = replay(game, Path(tmp), True)
            if actual != reference:
                raise SystemExit(f'{game}: different video, audio or SRAM')
            print(f'{game}: 1500 frames + 1500 after reopening the save; video, audio and SRAM match', flush=True)
