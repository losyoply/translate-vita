#!/bin/bash
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${PROBE_OUT:?}"
ASSETS="${PROBE_ASSETS:?}"
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -DVTC_TRIAL_SETUP -I"$ASSETS" \
  -Wl,-q,-z,nocopyreloc -o "$OUT/trial_setup.elf" "$HERE/setup.c" \
  -lSceDisplay_stub -lSceCtrl_stub -lSceIofilemgr_stub -lSceSysmem_stub \
  -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lSceProcessmgr_stub -ltaihen_stub
vita-elf-create "$OUT/trial_setup.elf" "$OUT/trial_setup.velf"
vita-make-fself -c "$OUT/trial_setup.velf" "$OUT/trial_setup.bin"
vita-mksfoex -s TITLE_ID=VTDP00001 'Vita Translate Hook Trial' "$OUT/trial_setup.sfo"
vita-pack-vpk -s "$OUT/trial_setup.sfo" -b "$OUT/trial_setup.bin" \
  -a "$OUT/vitatranslate_offline_trial.suprx=trial.suprx" "$OUT/VitaTranslate-Hook-Trial.vpk"
