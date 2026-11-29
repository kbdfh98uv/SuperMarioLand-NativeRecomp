"""Build actual Win32 Land 2 frontends using synthetic cartridges only."""
from pathlib import Path
import os
import argparse
import time
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]

def launch_check(exe, cwd):
    # Run from another directory to verify portable save/config location.
    import ctypes
    from ctypes import wintypes
    u = ctypes.WinDLL('user32', use_last_error=True)
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    callback = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    u.EnumWindows.argtypes = [callback, wintypes.LPARAM]
    u.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
    u.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    u.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
    u.SetWindowPos.argtypes = [wintypes.HWND, wintypes.HWND, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, wintypes.UINT]
    u.SendMessageTimeoutW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM, wintypes.UINT, wintypes.UINT, ctypes.POINTER(ctypes.c_size_t)]
    u.SendMessageTimeoutW.restype = wintypes.LPARAM
    u.IsIconic.argtypes = [wintypes.HWND]
    u.GetWindowRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]
    k.CreateFileW.argtypes = [wintypes.LPCWSTR,wintypes.DWORD,wintypes.DWORD,wintypes.LPVOID,
                              wintypes.DWORD,wintypes.DWORD,wintypes.HANDLE]
    k.CreateFileW.restype = wintypes.HANDLE
    k.CloseHandle.argtypes = [wintypes.HANDLE]
    invalid = ctypes.c_void_p(-1).value
    dx = '_DX_' in exe.name
    lock = exe.parent / ('sml2dx.sav.lock' if dx else 'sml2.sav.lock')
    cfg = exe.parent / ('Super Mario Land 2 DX Recomp.cfg' if dx else 'Super Mario Land 2 Recomp.cfg')
    save = exe.parent / ('sml2dx.sav' if dx else 'sml2.sav')
    backup = save.with_suffix('.sav.bak')
    initial = bytes([42]) + bytes(8191)
    # A size-valid backup and truncated main simulate recovery without changing SRAM.
    backup.write_bytes(initial)
    save.write_bytes(b'truncated')
    child = subprocess.Popen([str(exe)], cwd=cwd)
    windows = []
    @callback
    def visit(hwnd, unused):
        pid = wintypes.DWORD()
        u.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        name = ctypes.create_unicode_buffer(128)
        if pid.value == child.pid and u.GetClassNameW(hwnd,name,128) and name.value == 'MarioLand95':
            windows.append(hwnd)
        return True
    try:
        for _ in range(100):
            if child.poll() is not None: raise RuntimeError(f'{exe.name}: early exit {child.returncode}')
            u.EnumWindows(visit,0)
            if windows: break
            time.sleep(.1)
        assert windows, 'Game window did not open'
        assert lock.is_file()
        h = k.CreateFileW(str(lock),0xc0000000,0,None,3,0x80,None)
        if h != invalid:
            k.CloseHandle(h)
            raise AssertionError('Save lock was not exclusive')
        assert ctypes.get_last_error() == 32
        # Exercise a non-native aspect ratio, pause/resume and minimize/restore.
        def wait_window(predicate, description):
            deadline = time.monotonic() + 5
            while time.monotonic() < deadline:
                assert child.poll() is None
                if predicate(): return
                time.sleep(.05)
            raise AssertionError(description)
        def resized():
            rect = wintypes.RECT()
            return u.GetWindowRect(windows[0],ctypes.byref(rect)) and rect.right-rect.left == 720 and rect.bottom-rect.top == 430
        # Cross-thread window requests must not block the CI process indefinitely.
        assert u.SetWindowPos(windows[0],None,0,0,720,430,0x4014)
        wait_window(resized,'Window resize did not complete')
        # Exercise both new performance switches and the in-process CSV on the
        # actual synthetic Win32 frontend. A machine without audio is valid.
        import csv
        perf=exe.parent / (cfg.stem+'.perf.csv')
        assert u.PostMessageW(windows[0],0x111,112,0)
        wait_window(lambda: perf.is_file() and len(perf.read_bytes().splitlines())>=2,'Diagnostic did not collect a full interval')
        # Independent cache policy, with direct and forced-cache variants.
        # Only check availability of the command on current frontend: older
        # historical smoke tests run from their own pinned source checkout.
        assert u.PostMessageW(windows[0],0x111,115,0)
        def policy_seen(mode):
            with perf.open(newline='') as stream:
                return any(row.get('gdi_mode')==str(mode) and int(row['frames'])>0 for row in csv.DictReader(stream))
        wait_window(lambda: policy_seen(1),'Direct cache policy not observed')
        assert u.PostMessageW(windows[0],0x111,116,0)
        wait_window(lambda: policy_seen(2),'Forced cache policy not observed')
        assert u.PostMessageW(windows[0],0x111,114,0)
        assert u.PostMessageW(windows[0],0x111,111,0)
        assert u.PostMessageW(windows[0],0x111,113,0)
        def modes_seen():
            with perf.open(newline='') as stream:
                return any(row.get('fast_gdi')=='0' and row.get('batched')=='0' and int(row['frames'])>0 for row in csv.DictReader(stream))
        wait_window(modes_seen,'Diagnostic did not observe fallback modes')
        assert u.PostMessageW(windows[0],0x111,112,0)
        assert u.PostMessageW(windows[0],0x111,111,0)
        assert u.PostMessageW(windows[0],0x111,113,0)
        assert u.PostMessageW(windows[0],0x111,100,0)
        time.sleep(.2)
        # A synchronous request must also wake the indefinite paused wait.
        reply = ctypes.c_size_t()
        assert u.SendMessageTimeoutW(windows[0],0,0,0,2,3000,ctypes.byref(reply)), 'Paused window failed WM_NULL round trip'
        assert u.PostMessageW(windows[0],0x112,0xf020,0)  # WM_SYSCOMMAND / SC_MINIMIZE
        wait_window(lambda: u.IsIconic(windows[0]),'Window did not minimize')
        assert u.SendMessageTimeoutW(windows[0],0,0,0,2,3000,ctypes.byref(reply)), 'Minimized window failed WM_NULL round trip'
        assert u.PostMessageW(windows[0],0x112,0xf120,0)  # SC_RESTORE
        wait_window(lambda: not u.IsIconic(windows[0]),'Window did not restore')
        assert u.PostMessageW(windows[0],0x111,100,0)
        time.sleep(.2)
        assert child.poll() is None
        # Toggle mute through the real frontend, then close cleanly.
        assert u.PostMessageW(windows[0],0x111,102,0)
        assert u.PostMessageW(windows[0],0x10,0,0)
        assert child.wait(timeout=15) == 0
        assert cfg.read_bytes()[:4] == bytes([83,77,1,1]), cfg.read_bytes().hex()
        assert save.read_bytes() == initial, 'Primary save was not repaired'
        assert backup.read_bytes() == initial, 'Good backup was overwritten'
        h = k.CreateFileW(str(lock),0xc0000000,0,None,3,0x80,None)
        assert h != invalid, 'Save lock remained held after exit'
        k.CloseHandle(h)
        assert not (cwd/lock.name).exists()
        assert not (cwd/cfg.name).exists()
        print(f'{exe.name}: window, exclusive save lock, backup recovery, preferences and clean exit OK')
    finally:
        if child.poll() is None:
            child.kill()
            child.wait()

def run(args, cwd):
    subprocess.run([str(x) for x in args], cwd=cwd, check=True)
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--land1', action='store_true', help='Build both Land 1 targets on a Linux host with Clang/LLD')
parser.add_argument('--generate-only', type=Path, help='Export only synthetic Land 1 generated files for a Windows CI build')
parser.add_argument('--lto',action='store_true',help='Use experimental LTO build')
parser.add_argument('--small-aot',action='store_true',help='Build lower-memory Land 2 profile')
args = parser.parse_args()
if args.generate_only and not args.land1: parser.error('--generate-only requires --land1')
if args.land1 and os.name == 'nt': parser.error('--land1 is a Linux host check')
games = ('mono','dx') if args.land1 else ('sml2','sml2dx')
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
    if args.land1:
        script = """
from preparar_roms import prepare
for game,size,h in [('mono',65536,(0,1,1,0)),('dx',262144,(0xc0,0x1b,3,2))]:
    rom=bytearray([0x76])*size
    rom[0x100:0x104]=bytes([0xc3,0x50,0x01,0])
    rom[0x150:0x152]=bytes([0x18,0xfe])
    rom[0x134:0x143]=b'SYNTHETIC'+bytes(6)
    rom[0x143],rom[0x147],rom[0x148],rom[0x149]=h
    rom[0x14d]=(-sum(rom[0x134:0x14d])-25)&255
    rom[0x14e:0x150]=bytes(2)
    rom[0x14e:0x150]=(sum(rom)&65535).to_bytes(2,'big')
    prepare(game,bytes(rom))
"""
    run([sys.executable, '-c', script], root)
    if args.generate_only:
        destination = args.generate_only.resolve()
        for name in ('generated', 'generated_dx'):
            relative = Path('recomp/supermarioland-recomp-main') / name
            (destination/relative).mkdir(parents=True, exist_ok=True)
            for filename in ('rom.c','rom.h','rom_rom.c'):
                shutil.copyfile(root/relative/filename, destination/relative/filename)
        (destination/'aot').mkdir(parents=True, exist_ok=True)
        for game in games:
            shutil.copyfile(root/'aot'/f'{game}.c', destination/'aot'/f'{game}.c')
        print('Exported synthetic Land 1 build inputs only')
        sys.exit(0)
    out = root/'out'
    for game in games:
        run([sys.executable, 'win95/build.py', '--game', game, '--jobs', '2', '--out-dir', out,*(['--lto'] if args.lto else []),*(['--small-aot'] if args.small_aot else [])], root)
    exes = list(out.glob('*.exe'))
    assert len(exes) == 2
    for exe in exes:
        data = exe.read_bytes()
        offset = int.from_bytes(data[0x3c:0x40], 'little')
        assert data[:2] == b'MZ' and data[offset:offset+4] == b'PE\x00\x00'
        assert int.from_bytes(data[offset+4:offset+6], 'little') == 0x14c
        assert int.from_bytes(data[offset+24:offset+26], 'little') == 0x10b
        print(f'{exe.name}: Win32 x86 PE32, {len(data)} bytes')
        if os.name == 'nt': launch_check(exe, root)
