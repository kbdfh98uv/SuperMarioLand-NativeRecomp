"""Build actual Win32 Land 2 frontends using synthetic cartridges only."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
def run(args, cwd):
    subprocess.run([str(x) for x in args], cwd=cwd, check=True)
with tempfile.TemporaryDirectory(prefix='sml-win32-') as tmp:
    root = Path(tmp) / 'source'
    root.mkdir()
    for directory in ('recomp', 'aot', 'win95', 'build'):
        shutil.copytree(ROOT/directory, root/directory, ignore=shutil.ignore_patterns(
            'generated*', 'obj_*', 'local', 'gbrecomp-host', '__pycache__',
            'mono.c', 'dx.c', 'sml2.c', 'sml2dx.c', '*.trace'))
    (root/'compilador').mkdir()
    shutil.copyfile(ROOT/'compilador/ediciones.json', root/'compilador/ediciones.json')
    shutil.copyfile(ROOT/'preparar_roms.py', root/'preparar_roms.py')
    script = """
from preparar_roms import prepare
for game, size, header in [('sml2', 512*1024, (0, 3, 4, 2)),
                            ('sml2dx', 1024*1024, (0xc0, 0x1b, 5, 2))]:
    rom = bytearray(size)
    rom[0x100:0x102] = b'\\x18\\xfe' # synthetic infinite loop
    rom[0x143], rom[0x147], rom[0x148], rom[0x149] = header
    prepare(game, bytes(rom))
"""
    run([sys.executable, '-c', script], root)
    out = root/'out'
    for game in ('sml2', 'sml2dx'):
        run([sys.executable, 'win95/build.py', '--game', game, '--jobs', '2', '--out-dir', out], root)
    exes = list(out.glob('*.exe'))
    assert len(exes) == 2
    for exe in exes:
        data = exe.read_bytes()
        offset = int.from_bytes(data[0x3c:0x40], 'little')
        assert data[:2] == b'MZ' and data[offset:offset+4] == b'PE\x00\x00'
        assert int.from_bytes(data[offset+4:offset+6], 'little') == 0x14c
        assert int.from_bytes(data[offset+24:offset+26], 'little') == 0x10b
        print(f'{exe.name}: Win32 x86 PE32, {len(data)} bytes')
