#!/bin/bash
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${BROKER_OUT:?}"
ASSETS="${PROBE_ASSETS:?}"
flags=()
if [[ "${VTB_I4_LOADER:-0}" == 1 ]]; then
  flags=(-DVTB_LOADER_PATH='"ux0:data/vitatranslate_offline_broker.i4.skprx"')
fi
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror "${flags[@]}" -I"$ASSETS" -Wl,-q,-z,nocopyreloc -o "$OUT/broker_loader.elf" "$HERE/broker_loader.c" -lSceDisplay_stub -lSceCtrl_stub -lSceIofilemgr_stub -lSceSysmem_stub -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lSceProcessmgr_stub -ltaihen_stub
vita-elf-create "$OUT/broker_loader.elf" "$OUT/broker_loader.velf"
vita-make-fself -c "$OUT/broker_loader.velf" "$OUT/broker_loader.bin"
if [[ "${VTB_I4_LOADER:-0}" == 1 ]]; then
  title=VTBL00002; name='Vita Translate I4 Broker Test'; file=VitaTranslate-I4-Broker-Test.vpk
else
  title=VTBL00001; name='Vita Translate Broker Test'; file=VitaTranslate-Broker-Test.vpk
fi
vita-mksfoex -s TITLE_ID="$title" "$name" "$OUT/broker_loader.sfo"
vita-pack-vpk -s "$OUT/broker_loader.sfo" -b "$OUT/broker_loader.bin" -a "$OUT/vitatranslate_offline_broker.skprx=broker.skprx" "$OUT/$file"
