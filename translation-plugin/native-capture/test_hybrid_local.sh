#!/bin/bash
# Host real SQLite and bitmap tests. All generated data stays in ignored build/.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
DB="$HERE/../offline-db"
OUT="${HYBRID_LOCAL_OUT:-$HERE/../../build/integration-i2b}"
mkdir -p "$OUT"
FONT="${UNIFONT_SOURCE:-$OUT/unifont_all-16.0.04.hex.gz}"
test -f "$FONT" || { echo 'Set UNIFONT_SOURCE to pinned upstream archive (see third-party-notices/Unifont.md)' >&2; exit 1; }
python3 "$HERE/generate_hybrid_font.py" "$FONT" "$OUT/hybrid_font_data.inc"
flags=(-std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -I"$OUT")
common=("$HERE/hybrid_text.c" "$HERE/hybrid_font.c" "$DB/utf8.c")
"${CC:-cc}" "${flags[@]}" "${common[@]}" "$HERE/test_hybrid_text.c" -o "$OUT/test_hybrid_text"
"$OUT/test_hybrid_text"
"${CC:-cc}" "${flags[@]}" "${common[@]}" "$HERE/hybrid_local.c" "$HERE/hybrid_state.c" "$DB/index.c" "$DB/import.c" "$DB/service.c" "$DB/service_worker.c" "$HERE/test_hybrid_local.c" -lsqlite3 -o "$OUT/test_hybrid_local"
"$OUT/test_hybrid_local"
"${CC:-cc}" "${flags[@]}" "$DB/index.c" "$DB/utf8.c" "$HERE/test_fragment_assembly.c" -lsqlite3 -o "$OUT/test_fragment_assembly"
"$OUT/test_fragment_assembly"
python3 "$HERE/../../scripts/make_stride_glyph_map.py" --out "$OUT/stride_glyph_map.h"
"${CC:-cc}" "${flags[@]}" "${common[@]}" "$HERE/hybrid_local.c" "$HERE/hybrid_state.c" "$DB/index.c" "$DB/import.c" "$DB/service.c" "$DB/service_worker.c" "$HERE/test_stride_record.c" -lsqlite3 -o "$OUT/test_stride_record"
"$OUT/test_stride_record"
