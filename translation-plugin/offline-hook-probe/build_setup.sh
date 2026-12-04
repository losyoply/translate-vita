#!/bin/bash
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${PROBE_OUT:?}"
ASSETS="${PROBE_ASSETS:?}"
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -I"$ASSETS" \
  -Wl,-q,-z,nocopyreloc -o "$OUT/setup.elf" "$HERE/setup.c" \
  -lSceDisplay_stub -lSceCtrl_stub -lSceIofilemgr_stub -lSceSysmem_stub \
  -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lSceProcessmgr_stub -ltaihen_stub
vita-elf-create "$OUT/setup.elf" "$OUT/setup.velf"
vita-make-fself -c "$OUT/setup.velf" "$OUT/setup.bin"
vita-mksfoex -s TITLE_ID=VTDP00001 'Vita Translate Hook Probe' "$OUT/setup.sfo"
vita-pack-vpk -s "$OUT/setup.sfo" -b "$OUT/setup.bin" \
  -a "$OUT/vitatranslate_offline_probe.suprx=probe.suprx" "$OUT/VitaTranslate-Hook-Probe.vpk"
