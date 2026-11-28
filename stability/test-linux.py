"""Exercise real Linux frontends with synthetic inputs, never private ROMs."""
import pathlib
import subprocess
import sys
import tempfile
import shutil
ROOT=pathlib.Path(__file__).resolve().parents[1]
def run(*args,**kwargs):
    return subprocess.run([str(a) for a in args],cwd=ROOT,check=True,**kwargs)
run(sys.executable,'-c',"""
from preparar_roms import prepare
for game,size,h in [('sml2',524288,(0,3,4,2)),('sml2dx',1048576,(192,27,5,2))]:
    rom=bytearray(size)
    rom[0x100:0x102]=bytes([0x18,0xfe])
    rom[0x143],rom[0x147],rom[0x148],rom[0x149]=h
    prepare(game,bytes(rom))
""")
with tempfile.TemporaryDirectory() as d:
    out=pathlib.Path(d)
    small='--small-aot' in sys.argv[1:]
    games=('SuperMarioLand2','SuperMarioLand2DX') if small else ('SuperMarioLand','SuperMarioLandDX','SuperMarioLand2','SuperMarioLand2DX')
    for target in (('sml2','sml2dx') if small else ('all',)):
        run(sys.executable,'linux/build.py','--game',target,'--generated','--out-dir',out,*(['--lto'] if '--lto' in sys.argv[1:] else []),*(['--small-aot'] if small else []))
    assert (out/'Coleccion').read_bytes()[:4]==bytes([127,69,76,70])
    for game in games:
        exe=out/game
        assert exe.read_bytes()[:4]==bytes([127,69,76,70])
        if game.startswith('SuperMarioLand2'):
            save=out/('sml2dx.sav' if game.endswith('DX') else 'sml2.sav')
            data=bytes([42])+bytes(8191)
            save.write_bytes(b'broken')
            save.with_suffix('.sav.bak').write_bytes(data)
        result=run('xvfb-run','-a',exe,'--mute','--frames','120',capture_output=True,text=True,timeout=30)
        assert 'frames=120 drawn=120' in result.stdout,result.stdout
        if game.startswith('SuperMarioLand2'):
            assert save.read_bytes()==data
            assert save.with_suffix('.sav.bak').read_bytes()==data
        titles={'SuperMarioLand':'Super Mario Land Recomp','SuperMarioLandDX':'Super Mario Land DX Recomp','SuperMarioLand2':'Super Mario Land 2 Recomp','SuperMarioLand2DX':'Super Mario Land 2 DX Recomp'}
        cfg=out/(titles[game]+'.cfg')
        prefs=cfg.read_bytes()
        assert len(prefs)==8 and prefs[:3]==bytes([83,77,1]) and prefs[3]&1
        # A saved light-mode preference must survive a new process.
        cfg.write_bytes(prefs[:3]+bytes([prefs[3]|2])+prefs[4:])
        repeat=run('xvfb-run','-a',exe,'--mute','--frames','10',capture_output=True,text=True,timeout=30)
        assert 'frames=10 drawn=5' in repeat.stdout,repeat.stdout
        print(game, result.stdout.strip(),repeat.stdout.strip(),flush=True)

    # Run the real selector with harmless launch markers, isolated from games.
    ui=out/'selector-test';ui.mkdir()
    shutil.copyfile(out/'Coleccion',ui/'Coleccion')
    (ui/'Coleccion').chmod(0o755)
    for name in ('SuperMarioLand','SuperMarioLandDX','SuperMarioLand2','SuperMarioLand2DX'):
        stub=ui/name
        stub.write_text("#!/bin/sh\nprintf '%s' \"$0\" > selected.txt\n")
        stub.chmod(0o755)
    run('xvfb-run','-a',sys.executable,ROOT/'stability/test-linux-selector.py',ui,timeout=30)
