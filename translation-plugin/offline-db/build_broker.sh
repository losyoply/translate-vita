#!/bin/bash
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${BROKER_OUT:?}"
mkdir -p "$OUT/stubs"
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -fno-builtin -mfloat-abi=soft -mgeneral-regs-only -ffunction-sections -fdata-sections -nostdlib \
  -Wl,-q,-z,nocopyreloc,--gc-sections,--undefined=module_stop,--undefined=vtoBrokerCall,-e,module_start \
  -o "$OUT/broker.elf" "$HERE/broker_kernel.c" "$HERE/broker_core.c" \
  -lSceThreadmgrForDriver_stub -lSceSysclibForDriver_stub -lSceSysmemForDriver_stub -lSceCpuForDriver_stub -lSceSysrootForKernel_stub -lSceIofilemgrForDriver_stub -lgcc
vita-elf-create -e "$HERE/broker_exports.yml" "$OUT/broker.elf" "$OUT/broker.velf"
vita-make-fself -c "$OUT/broker.velf" "$OUT/vitatranslate_offline_broker.skprx"
vita-elf-export k "$OUT/broker.elf" "$HERE/broker_exports.yml" "$OUT/broker-nids.yml"
vita-libs-gen "$OUT/broker-nids.yml" "$OUT/stubs"
make -C "$OUT/stubs" -j2
arm-vita-eabi-size "$OUT/broker.elf"
