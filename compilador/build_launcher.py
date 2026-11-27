"""Rebuild the small Win64 GUI launcher with the same portable LLVM tools."""
from pathlib import Path
import os
import subprocess
import tempfile

here = Path(__file__).resolve().parent
root = here.parent
clang = os.environ.get('CLANG', 'clang')
link = os.environ.get('LLD_LINK', 'lld-link')
with tempfile.TemporaryDirectory() as tmp:
    obj = Path(tmp) / 'launcher.obj'
    subprocess.run([clang, '-target', 'x86_64-pc-windows-msvc', '-ffreestanding',
                    '-fno-builtin', '-fno-stack-protector', '-Os', '-c',
                    str(here/'launcher.c'), '-o', str(obj)], check=True)
    libs = []
    for dll, exports in {'kernel32': ['GetModuleFileNameW','GetSystemDirectoryW','ExitProcess'],
                         'user32': ['MessageBoxW'], 'shell32': ['ShellExecuteW']}.items():
        definition = Path(tmp)/(dll+'.def')
        lib = Path(tmp)/(dll+'.lib')
        definition.write_text('LIBRARY '+dll+'.dll\nEXPORTS\n'+'\n'.join(exports)+'\n', encoding='ascii')
        subprocess.run([link,'/lib','/machine:x64',f'/def:{definition}',f'/out:{lib}'],check=True)
        libs.append(str(lib))
    subprocess.run([link,'/entry:entry','/subsystem:windows,6.0','/machine:x64',
                    '/nodefaultlib','/opt:ref','/timestamp:0',f'/out:{root/"Compilador.exe"}',
                    str(obj),*libs],check=True)
