#!/bin/bash
# Isolated local candidate, default unpinned and incapable of patching a text site.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
R="${RUBI_SOURCE:?}"
OUT="${PROBE_OUT:?}"
ASSETS="${PROBE_ASSETS:?}"
[[ "$(git -C "$R" rev-parse HEAD)" == c780e8027553e4afc1ec78f5fe33a7e1ac35b9b1 ]] || exit 1
mkdir -p "$OUT"
flags=()
if [[ "${VTC_TRIAL_LOCAL_PIN_101:-0}" == 1 ]]; then flags+=(-DVTC_TRIAL_LOCAL_PIN_101); fi
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -fno-builtin -fshort-wchar -ffunction-sections -fdata-sections \
  "${flags[@]}" \
  -I"$R/core" -I"$R/include" -I"$ASSETS" -nostdlib -Wl,-q,-z,nocopyreloc,--gc-sections,--undefined=module_stop,-e,module_start \
  -o "$OUT/trial.elf" "$HERE/trial.c" "$R/game_ocr/hooks_observer.S" "$R/core/hook_luna.c" "$R/core/hook_place.c" \
  "$R/core/hook_text.c" "$R/core/hook_re.c" "$R/core/hook_stream.c" "$R/core/sfo.c" "$R/shell/libc_shim.c" \
  -lSceDisplay_stub -lSceSysmem_stub -lSceLibKernel_stub -lSceIofilemgr_stub -lSceKernelThreadMgr_stub \
  -lSceAppMgr_stub_weak -lSceKernelModulemgr_stub_weak -ltaihen_stub -lgcc
vita-elf-create -e "$HERE/trial_exports.yml" "$OUT/trial.elf" "$OUT/trial.velf"
vita-make-fself "$OUT/trial.velf" "$OUT/vitatranslate_offline_trial.suprx"
arm-vita-eabi-size "$OUT/trial.elf"
