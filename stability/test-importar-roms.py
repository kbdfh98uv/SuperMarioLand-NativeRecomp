"""ROM-free regression tests for the private input importer."""
import hashlib
from pathlib import Path
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from importar_roms import collect, install, MAX_BYTES

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    base, patch = b'synthetic base', b'synthetic patch'
    catalog = {
        ('sha1', hashlib.sha1(base).hexdigest()): 'sml2.gb',
        ('sha256', hashlib.sha256(patch).hexdigest()): 'sml2dx.ips',
    }
    archive = root / 'inputs.zip'
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('../../arbitrary.GB', base)
        z.writestr('duplicate.gb', base)
        z.writestr('nested/patch.IPS', patch)
        z.writestr('wrong.gb', b'wrong revision')
        z.writestr('oversize.gb', b'x' * (MAX_BYTES + 1))
        z.writestr('notes.txt', base)
    folder = root / 'more'
    folder.mkdir()
    (folder / 'renamed.ips').write_bytes(patch)
    found = collect([archive, folder], catalog)
    assert found == {'sml2.gb': base, 'sml2dx.ips': patch}
    dest = root / 'roms'
    install(found, dest, dry_run=True)
    assert not dest.exists()
    install(found, dest)
    assert (dest / 'sml2.gb').read_bytes() == base
    assert (dest / 'sml2dx.ips').read_bytes() == patch
    assert set(p.name for p in dest.iterdir()) == set(found)
    install(found, dest)
    (dest / 'sml2dx.ips').write_bytes(b'existing')
    (dest / 'sml2.gb').unlink()
    try:
        install(found, dest)
    except ValueError:
        pass
    else:
        raise AssertionError('Existing file was not protected')
    assert not (dest / 'sml2.gb').exists()
    assert (dest / 'sml2dx.ips').read_bytes() == b'existing'
    install(found, dest, replace=True)
    assert (dest / 'sml2dx.ips').read_bytes() == patch
    assert collect([folder / 'renamed.ips'], catalog) == {'sml2dx.ips': patch}
print('Private input importer: OK')
