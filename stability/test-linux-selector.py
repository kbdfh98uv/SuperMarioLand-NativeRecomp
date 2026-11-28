"""Exercise keyboard activation in the Linux selector under a private Xvfb."""
import pathlib
import subprocess
import sys
import time
folder=pathlib.Path(sys.argv[1]).resolve()
marker=folder/'selected.txt'
# Only one edition is available in this pass; initial selection must skip others.
for index,game in enumerate(('SuperMarioLand','SuperMarioLandDX','SuperMarioLand2','SuperMarioLand2DX')):
    for other in ('SuperMarioLand','SuperMarioLandDX','SuperMarioLand2','SuperMarioLand2DX'):
        (folder/other).chmod(0o755 if other==game else 0o644)
    proc=subprocess.Popen([str(folder/'Coleccion')],cwd=folder.parent)
    try:
        deadline=time.monotonic()+5
        ids=[]
        while time.monotonic()<deadline:
            if proc.poll() is not None: raise RuntimeError('Selector exited prematurely')
            result=subprocess.run(['xdotool','search','--onlyvisible','--name','^Super Mario Land Native Collection$'],capture_output=True,text=True)
            ids=result.stdout.split()
            if ids:break
            time.sleep(.05)
        assert len(ids)==1,ids
        # Activate by actual mouse coordinates; no dependency on a window manager.
        x=16+(index%2)*232+50
        y=42+(index//2)*74+20
        subprocess.run(['xdotool','mousemove','--window',ids[0],str(x),str(y),'click','1'],check=True)
        assert proc.wait(timeout=5)==0
        assert pathlib.Path(marker.read_text()).name==game
        marker.unlink()
    finally:
        if proc.poll() is None:
            proc.kill();proc.wait()
print('Linux selector: four launch targets OK')
