#!/bin/bash
# Reproducible host test and ARM object archive, not a VPK or device change.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${VTO_OUT:?set isolated build output}"
mkdir -p "$OUT"
if [[ "${1:-}" == arm ]]; then
  for f in index import; do
    arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -DVTO_VITA -ffunction-sections -fdata-sections -c "$HERE/$f.c" -o "$OUT/$f.o"
  done
  arm-vita-eabi-ar rcs "$OUT/libvt_offline_db.a" "$OUT/index.o" "$OUT/import.o"
  arm-vita-eabi-size "$OUT/index.o" "$OUT/import.o"
else
  cc -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer "$HERE/index.c" "$HERE/import.c" "$HERE/test_index.c" -lsqlite3 -o "$OUT/test_index"
  "$OUT/test_index"
  if [[ -n "${RUBI_SOURCE:-}" ]]; then
    R="$RUBI_SOURCE"
    [[ "$(git -C "$R" rev-parse HEAD)" == c780e8027553e4afc1ec78f5fe33a7e1ac35b9b1 ]]
    cc -std=c11 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -I"$R/core" \
      "$HERE/index.c" "$HERE/test_hook_index.c" "$R/core/hook_luna.c" "$R/core/hook_place.c" "$R/core/hook_re.c" "$R/core/hook_text.c" "$R/core/hook_stream.c" -lsqlite3 -o "$OUT/test_hook_index"
    "$OUT/test_hook_index"
  fi
fi
