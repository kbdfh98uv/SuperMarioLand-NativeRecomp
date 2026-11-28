#!/usr/bin/env python3
"""Prepare private game data and compile the selected Win32 edition(s)."""
import argparse, subprocess, sys
from pathlib import Path
ROOT=Path(__file__).resolve().parent
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--game',choices=['mono','dx','sml2','sml2dx','both','all','selector'],default='both')
    p.add_argument('--jobs',type=int,choices=range(1,5),default=2)
    p.add_argument('--out-dir',type=Path,default=ROOT/'salida')
    p.add_argument('--lto',action='store_true',help='Experimental Win32 link-time optimization')
    p.add_argument('--small-aot',action='store_true',help='Optional lower-memory native-handler profile (all editions)')
    a=p.parse_args()
    try:
        if a.game != 'selector':
            subprocess.run([sys.executable,str(ROOT/'preparar_roms.py'),'--game',a.game],check=True)
        subprocess.run([sys.executable,str(ROOT/'win95/build.py'),'--game',a.game,'--jobs',str(a.jobs),'--out-dir',str(a.out_dir.resolve()),*(['--lto'] if a.lto else []),*(['--small-aot'] if a.small_aot else [])],check=True)
        if a.game != 'selector':
            subprocess.run([sys.executable,str(ROOT/'win95/build.py'),'--game','selector','--out-dir',str(a.out_dir.resolve())],check=True)
    except subprocess.CalledProcessError as e: sys.exit(e.returncode)
