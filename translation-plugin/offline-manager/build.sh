#!/bin/bash
# Run asset generation on host, then ARM build inside existing VitaSDK.
# Independent Title ID, no desktop code or taiHEN imports.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${VOU_OUT:?set isolated preview output directory}"
mkdir -p "$OUT"
if [[ "${1:-}" == assets ]]; then
  cd "$OUT"
  "${BUILD_PYTHON:-python3}" "$HERE/generate_assets.py"
  exit 0
fi
DB="$HERE/../offline-db"
SQLITE="${SQLITE_SOURCE:?set verified SQLite source directory}"
SQL_FLAGS=(-DSQLITE_OS_OTHER=1 -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_WAL -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_TEMP_STORE=3 -DSQLITE_DEFAULT_CACHE_SIZE=64 -DSQLITE_DQS=0 -DSQLITE_TRUSTED_SCHEMA=0 -DSQLITE_OMIT_SHARED_CACHE -DSQLITE_MAX_MMAP_SIZE=0)
arm-vita-eabi-gcc -std=gnu11 -Os -ffunction-sections -fdata-sections "${SQL_FLAGS[@]}" -I"$SQLITE" -c "$SQLITE/sqlite3.c" -o "$OUT/sqlite3.o"
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -DVTO_VITA -DVTO_EMBEDDED_SQLITE -ffunction-sections -fdata-sections -I"$OUT/build" -I"$SQLITE" \
  -Wl,-q,-z,nocopyreloc,--gc-sections -o "$OUT/manager.elf" "$HERE/main.c" "$HERE/import_job.c" "$HERE/catalog.c" "$DB/index.c" "$DB/import.c" "$DB/utf8.c" "$DB/scoped_vfs.c" "$OUT/sqlite3.o" \
  -lSceDisplay_stub -lSceCtrl_stub -lSceTouch_stub -lSceIofilemgr_stub -lSceSysmem_stub \
  -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lScePgf_stub -lSceSysmodule_stub -lSceProcessmgr_stub -lSceAppUtil_stub -lm
vita-elf-create "$OUT/manager.elf" "$OUT/manager.velf"
vita-make-fself -c "$OUT/manager.velf" "$OUT/eboot.bin"
vita-mksfoex -s TITLE_ID=VTDU00001 'Vita Translate Offline' "$OUT/param.sfo"
vita-pack-vpk -s "$OUT/param.sfo" -b "$OUT/eboot.bin" -a "$OUT/build/icon0.png=sce_sys/icon0.png" "$OUT/VitaTranslate-Offline.vpk"
arm-vita-eabi-size "$OUT/manager.elf"
