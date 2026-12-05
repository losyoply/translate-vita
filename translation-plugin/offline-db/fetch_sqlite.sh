#!/bin/bash
# Official public-domain amalgamation, pinned byte-for-byte. No SDK changes.
set -euo pipefail
OUT="${SQLITE_SOURCE:?set isolated SQLite source directory}"
mkdir -p "$OUT"
ZIP="$OUT/sqlite-amalgamation-3540100.zip"
if [[ ! -f "$ZIP" ]]; then
  curl -fL --connect-timeout 10 --max-time 120 https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip -o "$ZIP.part"
  mv "$ZIP.part" "$ZIP"
fi
python3 - "$ZIP" "$OUT" <<'PY'
import hashlib, pathlib, sys, zipfile
p=pathlib.Path(sys.argv[1]); out=pathlib.Path(sys.argv[2]); raw=p.read_bytes()
assert hashlib.sha256(raw).hexdigest()=='0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9', 'SQLite archive hash mismatch'
with zipfile.ZipFile(p) as z:
    for name in ('sqlite3.c','sqlite3.h'):
        data=z.read('sqlite-amalgamation-3540100/'+name)
        (out/name).write_bytes(data)
print('SQLite 3.54.1 verified')
PY
