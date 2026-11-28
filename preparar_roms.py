#!/usr/bin/env python3
"""Build game-derived code locally from user-provided ROMs. No ROM downloads."""
import argparse, hashlib, os, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent
PROJECT = ROOT / 'recomp/supermarioland-recomp-main'
RECOMP = PROJECT / 'gbrecomp/recompiler'
INPUT = ROOT / 'roms'
WORK = ROOT / 'build/local'
SML2_SHA = 'bba408539ecbf8d322324956d859bc86e2a9977b'
SML2DX_PATCH_SHA256 = 'f4188e49044517db6f006528d64cbca02c7711ec3b85b179b89541c2c52f259a'
SML2DX_SHA256 = '1dd604a91b9ee99ef381cc795da3ae28c72d04ba9de78b355df829e56ce49c46'
MONO_SHA = '418203621b887caa090215d97e3f509b79affd3e'
BASE_SHA = '3a4ddb39b234a67ffb361ee7abc3d23e0a8b1c89'
DX_SHA = 'e33874064bba13f8871a8bfe8e5c695ab2e49580'
PATCH_SHA256 = '0eea0525561e43caafbaf8d565dad5972fba25d1a1eb026114648c3d13edf5a0'

def apply_ips(data, patch, max_size=262144):
    if len(data) > max_size: raise ValueError('ROM base demasiado grande')
    if not patch.startswith(b'PATCH'): raise ValueError('IPS invalido')
    out=bytearray(data); p=5
    def take(n):
        nonlocal p
        if p+n>len(patch): raise ValueError('IPS truncado')
        v=patch[p:p+n]; p+=n; return v
    while True:
        b=take(3)
        if b==b'EOF': break
        off=int.from_bytes(b,'big'); n=int.from_bytes(take(2),'big')
        if n: v=take(n)
        else:
            n=int.from_bytes(take(2),'big'); v=take(1)*n
            if not n: raise ValueError('RLE vacio')
        if off+n>max_size: raise ValueError(f'IPS excede el limite de {max_size} bytes')
        if off+n>len(out): out.extend(b'\0'*(off+n-len(out)))
        out[off:off+n]=v
    if len(patch)-p==3:
        n=int.from_bytes(take(3),'big')
        if n>max_size: raise ValueError('Tamano IPS invalido')
        out=out[:n]+b'\0'*max(0,n-len(out))
    elif p!=len(patch): raise ValueError('Datos extra tras EOF')
    return bytes(out)
def validate(data):
    if len(data)!=262144 or (data[0x143],data[0x147],data[0x148],data[0x149])!=(0xc0,0x1b,3,2): raise ValueError('Se esperaba un cartucho DX CGB/MBC5 de 256 KiB y 8 KiB RAM.')
    if ((-sum(data[0x134:0x14d])-25)&255)!=data[0x14d]: raise ValueError('Checksum de cabecera incorrecto.')
    if ((sum(data)-sum(data[0x14e:0x150]))&65535)!=int.from_bytes(data[0x14e:0x150],'big'): raise ValueError('Checksum global incorrecto. Verifica la revision del IPS.')

def read_checked(path, expected, algorithm='sha1'):
    if not path.is_file():
        raise ValueError(f'Falta {path}. Consulta roms/README.md.')
    data = path.read_bytes()
    actual = hashlib.new(algorithm, data).hexdigest()
    if actual != expected:
        raise ValueError(f'Archivo incompatible: {path.name}. {algorithm}: {actual}; esperado: {expected}')
    return data

def get_rom(game):
    if game == 'mono':
        return read_checked(INPUT/'sml_rev1.gb', MONO_SHA)
    if game == 'sml2':
        data = read_checked(INPUT/'sml2.gb', SML2_SHA)
        if len(data)!=524288 or tuple(data[i] for i in (0x147,0x148,0x149))!=(3,4,2):
            raise ValueError('Se esperaba Super Mario Land 2 DMG/MBC1, 512 KiB ROM y 8 KiB RAM.')
        return data
    if game == 'sml2dx':
        patched = INPUT/'sml2dx.gbc'
        if patched.is_file():
            return read_checked(patched, SML2DX_SHA256, 'sha256')
        base = read_checked(INPUT/'sml2.gb', SML2_SHA)
        patch = read_checked(INPUT/'sml2dx.ips', SML2DX_PATCH_SHA256, 'sha256')
        data = apply_ips(base, patch, max_size=1024*1024)
        if hashlib.sha256(data).hexdigest() != SML2DX_SHA256:
            raise ValueError('El resultado del IPS no coincide con Super Mario Land 2 DX 1.8.1 USA/Europe.')
        return data
    patched = INPUT/'smldx.gbc'
    if patched.is_file():
        data = read_checked(patched, DX_SHA)
    else:
        base = read_checked(INPUT/'sml_v1.0.gb', BASE_SHA)
        patch = read_checked(INPUT/'smldx.ips', PATCH_SHA256, 'sha256')
        data = apply_ips(base, patch)
    validate(data)
    if hashlib.sha1(data).hexdigest() != DX_SHA:
        raise ValueError('La ROM parcheada no coincide con DX 2.0 esperado.')
    return data

def run(args):
    subprocess.run([str(a) for a in args], cwd=ROOT, check=True)

def digest_paths(paths):
    h = hashlib.sha256()
    for f in sorted(paths):
        h.update(str(f.relative_to(ROOT)).encode()); h.update(b'\0'); h.update(f.read_bytes())
    return h.hexdigest()

def host_tool():
    WORK.mkdir(parents=True, exist_ok=True)
    tool = WORK/('gbrecomp.exe' if os.name == 'nt' else 'gbrecomp')
    sources = sorted((RECOMP/'src').rglob('*.cpp'))
    compiler = os.environ.get('CXX') or os.environ.get('CLANG') or 'clang++'
    signature = digest_paths(sources + list((RECOMP/'include').rglob('*.h'))) + compiler + sys.platform
    stamp = WORK/'gbrecomp.stamp'
    if tool.is_file() and stamp.is_file() and stamp.read_text() == signature:
        return tool
    print('Compilando el generador C++ local (solo cuando cambia)...', flush=True)
    flags = ['--driver-mode=g++'] if 'clang' in Path(compiler).name.lower() else []
    if os.name == 'nt':
        flags += ['--target=x86_64-w64-windows-gnu', '-static', '-DGB_PLATFORM_WINDOWS']
    else:
        flags += ['-DGB_PLATFORM_LINUX']
    temp = WORK/('gbrecomp-new.exe' if os.name=='nt' else 'gbrecomp-new')
    run([compiler,*flags,'-std=c++20','-O2','-I'+str(RECOMP/'include'),*sources,'-o',temp])
    os.replace(temp,tool); stamp.write_text(signature)
    return tool

def prepare(game, data):
    land2 = game in ('sml2', 'sml2dx')
    tool = None if land2 else host_tool()
    WORK.mkdir(parents=True, exist_ok=True)
    dest = PROJECT/('generated' if game == 'mono' else 'generated_' + game)
    aot = ROOT/'aot'/f'{game}.c'
    trace = ROOT/'aot'/f'{game}.trace'
    interpreter = PROJECT/'gbrecomp/runtime/src/interpreter.c'
    signature = hashlib.sha256(data).hexdigest()+digest_paths([ROOT/'aot/generate.py',interpreter,Path(__file__).resolve()]+([trace] if trace.is_file() else []))
    if tool:
        signature += hashlib.sha256(tool.read_bytes()).hexdigest()
    stamp=WORK/f'{game}.stamp'
    sources = ('rom_rom.c',) if land2 else ('rom.c','rom.h','rom_rom.c')
    if all((dest/n).is_file() for n in sources) and aot.is_file() and stamp.is_file() and stamp.read_text()==signature:
        print(f'{game}: codigo generado local actualizado.',flush=True); return
    print(f'{game}: generando C y tablas AOT desde la ROM validada...',flush=True)
    # A failed regeneration must never leave an old, valid-looking stamp.
    stamp.unlink(missing_ok=True)
    dest.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=WORK) as d:
        d=Path(d)
        if land2:
            source = d/'rom_rom.c'
            with source.open('w', encoding='ascii') as out:
                out.write('#include <stdint.h>\n#include <stddef.h>\nconst uint8_t rom_data[] = {\n')
                for pos in range(0, len(data), 32):
                    out.write(','.join(f'0x{x:02x}' for x in data[pos:pos+32])+',\n')
                out.write('};\nconst size_t rom_size = sizeof rom_data;\n')
            os.replace(source, dest/source.name)
        else:
            rom=d/('rom.gbc' if game=='dx' else 'rom.gb'); rom.write_bytes(data); gen=d/'gen'
            run([tool,rom.relative_to(ROOT),'-o',gen.relative_to(ROOT),'--no-comments'])
            for name in sources:
                os.replace(gen/name,dest/name)
    run([sys.executable,ROOT/'aot/generate.py',aot,*([trace] if trace.is_file() else [])])
    stamp.write_text(signature)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game',choices=['mono','dx','sml2','sml2dx','both','all'],default='both')
    args=parser.parse_args()
    games={'both':('mono','dx'),'all':('mono','dx','sml2','sml2dx')}.get(args.game,(args.game,))
    # Validate every requested input before any compilation.
    inputs={game:get_rom(game) for game in games}
    for game,data in inputs.items(): prepare(game,data)

if __name__=='__main__':
    try: main()
    except (ValueError,OSError,subprocess.CalledProcessError) as e: sys.exit(str(e))
