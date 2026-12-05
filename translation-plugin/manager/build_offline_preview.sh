#!/bin/bash
# Run asset generation on host, then ARM build inside existing VitaSDK.
# Separate Title ID prevents overwriting the current manager or Hook Trial.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${VOU_OUT:?set isolated preview output directory}"
mkdir -p "$OUT"
if [[ "${1:-}" == assets ]]; then
  cd "$OUT"
  "${BUILD_PYTHON:-python3}" "$HERE/generate_assets.py"
  exit 0
fi
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -DVTC_OFFLINE_UI_PREVIEW -ffunction-sections -fdata-sections -I"$OUT/build" \
  -Wl,-q,-z,nocopyreloc,--gc-sections -o "$OUT/manager.elf" "$HERE/manager.c" "$HERE/preview_admin.c" \
  -lSceDisplay_stub -lSceCtrl_stub -lSceTouch_stub -lSceIofilemgr_stub -lSceSysmem_stub \
  -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lScePgf_stub -lSceSysmodule_stub -lSceProcessmgr_stub -lSceAppUtil_stub -ltaihen_stub
vita-elf-create "$OUT/manager.elf" "$OUT/manager.velf"
vita-make-fself -c "$OUT/manager.velf" "$OUT/eboot.bin"
vita-mksfoex -s TITLE_ID=VTDU00001 'Vita Translate UI Preview' "$OUT/param.sfo"
vita-pack-vpk -s "$OUT/param.sfo" -b "$OUT/eboot.bin" -a "$OUT/build/icon0.png=sce_sys/icon0.png" "$OUT/VitaTranslate-UI-Preview.vpk"
arm-vita-eabi-size "$OUT/manager.elf"
