#!/bin/bash
# Build only against the audited Rubi revision, not moving HEAD. This is a
# local diagnostic, not a release or installer. Run inside existing VitaSDK.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
R="${RUBI_SOURCE:?set RUBI_SOURCE to the pinned Rubi checkout}"
OUT="${PROBE_OUT:?set PROBE_OUT to an isolated build directory}"
PIN=c780e8027553e4afc1ec78f5fe33a7e1ac35b9b1
if [[ "$(git -C "$R" rev-parse HEAD)" != "$PIN" ]]; then echo 'Rubi revision mismatch' >&2; exit 1; fi
mkdir -p "$OUT"
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -fno-builtin -fshort-wchar \
    -ffunction-sections -fdata-sections -I"$R/core" -I"$R/include" \
    -nostdlib -nostartfiles -Wl,-q,--gc-sections,--undefined=module_stop,--defsym,__sce_headroom=0x1000 \
    -Wl,-e,module_start -o "$OUT/offline-probe.elf" \
    "$HERE/probe.c" "$R/core/hook_luna.c" "$R/core/hook_place.c" "$R/core/hook_re.c" \
    "$R/core/hook_text.c" "$R/core/sfo.c" "$R/shell/libc_shim.c" \
    -lSceLibKernel_stub -lSceIofilemgr_stub -lSceKernelModulemgr_stub_weak -ltaihen_stub_weak -lgcc
vita-elf-create -e "$HERE/exports.yml" "$OUT/offline-probe.elf" "$OUT/offline-probe.velf"
vita-make-fself "$OUT/offline-probe.velf" "$OUT/vitatranslate_offline_probe.suprx"
arm-vita-eabi-size "$OUT/offline-probe.elf"
