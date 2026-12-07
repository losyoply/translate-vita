#!/bin/bash
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${BROKER_OUT:?}"
mkdir -p "$OUT/stubs"
profile_flags=(); profile_src=()
if [[ -n "${VT_RELEASE_DIGEST:-}" ]]; then
  [[ "$VT_RELEASE_DIGEST" =~ ^[0-9a-f]{64}$ ]]
  profile_flags+=("-DVTB_RELEASE_DIGEST=\"$VT_RELEASE_DIGEST\"")
fi
if [[ -n "${VT_BROKER_RUBI_CORE:-}" ]]; then
  profile_flags+=(-DVTB_GENERIC -DVTB_CATALOG_TITLES -I"$VT_BROKER_RUBI_CORE" -I"${VT_HOOK_CATALOG_DIR:?}")
  profile_src=("$VT_BROKER_RUBI_CORE/hook_profile_file.c")
fi
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -fno-builtin -mfloat-abi=soft -mgeneral-regs-only -ffunction-sections -fdata-sections -nostdlib \
  -Wl,-q,-z,nocopyreloc,--gc-sections,--undefined=module_stop,--undefined=vtoBrokerCall,-e,module_start \
  "${profile_flags[@]}" -o "$OUT/broker.elf" "$HERE/broker_kernel.c" "$HERE/broker_core.c" "${profile_src[@]}" \
  -lSceThreadmgrForDriver_stub -lSceSysclibForDriver_stub -lSceSysmemForDriver_stub -lSceCpuForDriver_stub -lSceSysrootForKernel_stub -lSceIofilemgrForDriver_stub -lgcc
vita-elf-create -e "$HERE/broker_exports.yml" "$OUT/broker.elf" "$OUT/broker.velf"
vita-make-fself -c "$OUT/broker.velf" "$OUT/vitatranslate_offline_broker.skprx"
vita-elf-export k "$OUT/broker.elf" "$HERE/broker_exports.yml" "$OUT/broker-nids.yml"
vita-libs-gen "$OUT/broker-nids.yml" "$OUT/stubs"
make -C "$OUT/stubs" -j2
arm-vita-eabi-size "$OUT/broker.elf"
