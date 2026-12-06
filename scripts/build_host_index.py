"""Build the desktop index helper from the same importer as the Vita.

Use the pinned, public-domain SQLite amalgamation on both release platforms.
No installed translation packs, secrets, or user configuration are inputs.
"""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
URL = 'https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip'
SHA = '0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9'

def build(out, archive=None):
    out = Path(out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    archive = Path(archive) if archive else out / 'sqlite-amalgamation-3540100.zip'
    if not archive.is_file():
        with urllib.request.urlopen(URL, timeout=120) as response:
            data = response.read(16 * 1024 * 1024 + 1)
        if len(data) > 16 * 1024 * 1024 or hashlib.sha256(data).hexdigest() != SHA:
            raise RuntimeError('SQLite download hash mismatch')
        archive.write_bytes(data)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != SHA:
        raise RuntimeError('SQLite archive hash mismatch')
    with zipfile.ZipFile(archive) as z:
        for name in ('sqlite3.c', 'sqlite3.h'):
            (out / name).write_bytes(z.read('sqlite-amalgamation-3540100/' + name))
    db = ROOT / 'translation-plugin/offline-db'
    manager = ROOT / 'translation-plugin/offline-manager'
    cc = os.environ.get('CC', 'gcc' if os.name == 'nt' else 'cc')
    helper = out / ('vt-offline-index.exe' if os.name == 'nt' else 'vt-offline-index')
    flags = ['-std=c11', '-O2', '-I', str(out), '-DSQLITE_THREADSAFE=0',
             '-DSQLITE_OMIT_LOAD_EXTENSION', '-DSQLITE_DQS=0', '-DSQLITE_TRUSTED_SCHEMA=0']
    if os.name == 'nt':
        flags += ['-municode', '-static', '-static-libgcc']
    subprocess.run([cc, *flags, str(manager / 'index_cli.c'), str(manager / 'import_job.c'),
                    str(db / 'index.c'), str(db / 'import.c'), str(db / 'utf8.c'),
                    str(out / 'sqlite3.c'), '-lm', '-o', str(helper)], check=True)
    print(helper)
    return helper

if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('--out', type=Path, default=ROOT / 'build/host-index')
    p.add_argument('--archive', type=Path)
    a = p.parse_args()
    build(a.out, a.archive)
