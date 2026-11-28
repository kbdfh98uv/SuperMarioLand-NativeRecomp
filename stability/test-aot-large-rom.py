"""Exercise the actual AOT generator on synthetic ROM data, never game ROMs."""
import importlib.util
from pathlib import Path
import sys
import tempfile
ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('aotgen', ROOT/'aot/generate.py')
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
assert mod.dispatch_type(65535) == 'uint16_t'
assert mod.dispatch_type(65536) == 'uint32_t'
with tempfile.TemporaryDirectory() as tmp:
    mod.ROOT = Path(tmp)
    dest = mod.ROOT/'recomp/supermarioland-recomp-main/generated_sml2'
    dest.mkdir(parents=True)
    rom = bytearray(512*1024)
    rom[0x4c000] = 0x3e
    rom[0x4c001] = 0x42
    (dest/'rom_rom.c').write_text(','.join(f'0x{x:02x}' for x in rom))
    trace = mod.ROOT/'trace.txt'
    trace.write_text('AOT 0 c000 3e 99 00 0\n')
    out = mod.ROOT/'sml2.c'
    sys.argv = ['generate.py', str(out), str(trace)]
    mod.main()
    generated = out.read_text()
    assert '#define RAM_KEY_BASE 0x800000u' in generated
    assert 'case 0x80c000:' in generated
    start = generated.index('static const uint16_t rom_dispatch[] = {')
    table = generated[start:].split('{',1)[1].split('};',1)[0]
    entries = [int(s) for s in table.replace('\n','').split(',') if s]
    assert len(entries) == len(rom)
    assert entries[0x4c000] != 0 and entries[0x4c000] != entries[0]
    assert entries[0x4c001] != 0
print('512 KiB AOT address separation: OK')
