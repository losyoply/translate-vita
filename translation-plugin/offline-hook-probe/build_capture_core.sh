#!/bin/bash
# Reproducible isolated object build; no installable module, no device access.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
R="${RUBI_SOURCE:?set RUBI_SOURCE to pinned Rubi checkout}"
OUT="${PROBE_OUT:?set PROBE_OUT to isolated output}"
PIN=c780e8027553e4afc1ec78f5fe33a7e1ac35b9b1
[[ "$(git -C "$R" rev-parse HEAD)" == "$PIN" ]] || { echo 'Rubi revision mismatch' >&2; exit 1; }
mkdir -p "$OUT"
flags=(-std=gnu11 -Os -Wall -Wextra -Werror -fno-builtin -fshort-wchar -ffunction-sections -fdata-sections -I"$R/core" -I"$R/include")
objects=()
for src in "$HERE/capture_adapter.c" "$R/core/hook_luna.c" "$R/core/hook_text.c" "$R/core/hook_re.c" "$R/core/hook_stream.c"; do
  name="$(basename "$src" .c)"
  obj="$OUT/$name.o"
  arm-vita-eabi-gcc "${flags[@]}" -c "$src" -o "$obj"
  objects+=("$obj")
done
arm-vita-eabi-ar rcs "$OUT/libvt_offline_capture.a" "${objects[@]}"
arm-vita-eabi-size "${objects[@]}"
arm-vita-eabi-nm -g --defined-only "$OUT/capture_adapter.o"
