#!/usr/bin/env python3
"""Import compatible private game files from local folders, ZIPs or individual files."""
import argparse
import hashlib
import os
from pathlib import Path
import tempfile
import zipfile

import preparar_roms as roms

ROOT = Path(__file__).resolve().parent
MAX_BYTES = 1024 * 1024
EXTENSIONS = {'.gb', '.gbc', '.ips'}
CATALOG = {
    ('sha1', roms.MONO_SHA): 'sml_rev1.gb',
    ('sha1', roms.BASE_SHA): 'sml_v1.0.gb',
    ('sha1', roms.DX_SHA): 'smldx.gbc',
    ('sha1', roms.SML2_SHA): 'sml2.gb',
    ('sha256', roms.PATCH_SHA256): 'smldx.ips',
    ('sha256', roms.SML2DX_PATCH_SHA256): 'sml2dx.ips',
    ('sha256', roms.SML2DX_SHA256): 'sml2dx.gbc',
}

def candidate(name):
    return Path(name).suffix.lower() in EXTENSIONS

def read_file(path):
    with path.open('rb') as stream:
        return stream.read(MAX_BYTES + 1)

def iter_inputs(source):
    if source.is_dir():
        for path in sorted(source.rglob('*')):
            if path.is_file() and not path.is_symlink() and candidate(path.name):
                yield str(path), read_file(path)
    elif source.suffix.lower() == '.zip':
        with zipfile.ZipFile(source) as archive:
            for member in archive.infolist():
                if not member.is_dir() and candidate(member.filename):
                    if member.file_size > MAX_BYTES:
                        print(f'Ignorado (tamano): {member.filename}')
                        continue
                    with archive.open(member) as stream:
                        yield member.filename, stream.read(MAX_BYTES + 1)
    elif source.is_file() and candidate(source.name):
        yield str(source), read_file(source)
    else:
        raise ValueError(f'Entrada no admitida: {source}')

def collect(sources, catalog=CATALOG):
    found = {}
    algorithms = {algorithm for algorithm, _ in catalog}
    for source in sources:
        for name, data in iter_inputs(source):
            if len(data) > MAX_BYTES:
                print(f'Ignorado (tamano): {name}')
                continue
            matches = {catalog[(algorithm, digest)] for algorithm in algorithms
                       if (digest := hashlib.new(algorithm, data).hexdigest())
                       and (algorithm, digest) in catalog}
            if not matches:
                print(f'Ignorado (revision o parche no compatible): {name}')
            for target in sorted(matches):
                if target in found and found[target] != data:
                    raise ValueError(f'Entradas distintas para {target}')
                found[target] = data
                print(f'Reconocido: {name} -> {target}')
    return found

def install(found, destination, replace=False, dry_run=False):
    # Check all conflicts before writing anything. ZIP entry names are never
    # used as output paths; only fixed names from CATALOG are accepted.
    for name, data in found.items():
        path = destination / name
        if path.is_symlink():
            raise ValueError(f'No se escribira sobre un enlace: {path}')
        if path.exists() and path.read_bytes() != data and not replace:
            raise ValueError(f'{path} ya existe y es diferente. Usa --replace para sustituirlo.')
    for name, data in sorted(found.items()):
        path = destination / name
        if path.is_file() and path.read_bytes() == data:
            print(f'Ya disponible: {path}')
            continue
        print(f'{"Se copiaria" if dry_run else "Importando"}: {path}')
        if dry_run:
            continue
        destination.mkdir(parents=True, exist_ok=True)
        with tempfile.NamedTemporaryFile(dir=destination, delete=False) as stream:
            temp = Path(stream.name)
            try:
                stream.write(data)
            except BaseException:
                stream.close()
                temp.unlink(missing_ok=True)
                raise
        try:
            os.replace(temp, path)
        finally:
            temp.unlink(missing_ok=True)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sources', nargs='+', type=Path)
    parser.add_argument('--replace', action='store_true', help='Replace incompatible existing local files')
    parser.add_argument('--dry-run', action='store_true', help='Identify files without writing')
    args = parser.parse_args()
    try:
        found = collect(args.sources)
        if not found:
            raise ValueError('No se encontro ningun archivo compatible.')
        install(found, ROOT / 'roms', args.replace, args.dry_run)
    except (OSError, ValueError, zipfile.BadZipFile, RuntimeError) as exc:
        parser.exit(1, f'Error: {exc}\n')

if __name__ == '__main__':
    main()
