"""Build a standalone desktop application on the target OS."""
from pathlib import Path
import subprocess
import os
import sys

root=Path(__file__).resolve().parents[1]
assets=Path(os.environ.get('VT_DESKTOP_ASSETS',str(root/'desktop-assets'))).resolve()
if sys.platform=='darwin':
    import tkinter
    if tkinter.TkVersion<8.6:
        raise RuntimeError('macOS packaging requires Python with Tk 8.6+; system Tk 8.5 can produce blank windows. Use the python.org Python 3.13 framework build.')
# PyInstaller splits --add-data/--add-binary on os.pathsep: ':' on POSIX (so the
# strings below are byte-identical to before) and ';' on Windows, where a ':'
# would be taken as part of the source path.
SEP=os.pathsep
args=[sys.executable,'-m','PyInstaller','--noconfirm','--clean','--onedir',
      '--windowed','--name','VitaTranslate','--paths','translation-plugin',
      '--paths','translation-plugin/native-capture',
      '--collect-submodules','uvicorn','--exclude-module','numpy',
      '--add-data',str(assets)+SEP+'desktop-assets',
      '--add-data','third-party-notices'+SEP+'third-party-notices',
      'desktop.py']
if sys.platform=='darwin':
    args[args.index('--windowed'):args.index('--windowed')]=['--osx-bundle-identifier','io.github.losyoply.vitatranslate']
helper=os.environ.get('VT_INDEX_HELPER')
if helper:
    path=Path(helper).resolve()
    if not path.is_file():raise RuntimeError('Offline index helper not found: '+str(path))
    args[args.index('desktop.py'):args.index('desktop.py')]=['--add-binary',str(path)+SEP+'desktop-assets']
subprocess.run(args,cwd=root,check=True)
