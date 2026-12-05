#!/bin/bash
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${BROKER_OUT:?}"
ASSETS="${PROBE_ASSETS:?}"
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -I"$ASSETS" -Wl,-q,-z,nocopyreloc -o "$OUT/broker_loader.elf" "$HERE/broker_loader.c" -lSceDisplay_stub -lSceCtrl_stub -lSceIofilemgr_stub -lSceSysmem_stub -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lSceProcessmgr_stub -ltaihen_stub
vita-elf-create "$OUT/broker_loader.elf" "$OUT/broker_loader.velf"
vita-make-fself -c "$OUT/broker_loader.velf" "$OUT/broker_loader.bin"
vita-mksfoex -s TITLE_ID=VTBL00001 'Vita Translate Broker Test' "$OUT/broker_loader.sfo"
vita-pack-vpk -s "$OUT/broker_loader.sfo" -b "$OUT/broker_loader.bin" -a "$OUT/vitatranslate_offline_broker.skprx=broker.skprx" "$OUT/VitaTranslate-Broker-Test.vpk"
