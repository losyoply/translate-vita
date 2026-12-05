#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT="$(cd ../.. && pwd)"
SDK="${VITASDK:-$ROOT/toolchain/vitasdk}"
export PATH="$SDK/bin:$PATH"
mkdir -p build
chmod 700 build
"${BUILD_PYTHON:-../.venv/bin/python}" generate_labels.py
if [[ "${PSV_DESKTOP:-0}" != 1 ]]; then python3 "$ROOT/scripts/prepare.py" headers; fi
BEAR="${BEARSSL_DIR:-$ROOT/toolchain/bearssl-0.6}"
REMOTE_ARGS=(-DPSV_REMOTE=1 -I"$BEAR/inc" -ffunction-sections -fdata-sections -fno-builtin)
if [[ "${PSV_DESKTOP:-0}" == 1 ]]; then REMOTE_ARGS+=(-DPSV_DESKTOP=1); fi
REMOTE_LIBS=("$BEAR/build/libbearssl.a")

arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -fno-tree-loop-distribute-patterns \
  "${REMOTE_ARGS[@]}" -Ibuild -I"${TAIHEN_DIR:-$SDK/arm-vita-eabi}/include" -L"${TAIHEN_DIR:-$SDK/arm-vita-eabi}/lib" -nostdlib -Wl,-q,-z,nocopyreloc,-e,module_start -o build/capture.elf main.c hybrid_state.c "${REMOTE_LIBS[@]}" \
  -lSceDisplay_stub -lSceSysmem_stub -lSceLibKernel_stub -lSceIofilemgr_stub \
  -lSceKernelThreadMgr_stub -lSceSysmodule_stub -lSceAppMgr_stub_weak -lSceNet_stub_weak -ltaihen_stub -lgcc
vita-elf-create -e exports.yml build/capture.elf build/capture.velf
if [[ "${PSV_DESKTOP:-0}" == 1 ]]; then
  vita-make-fself build/capture.velf build/psv_translate_capture.suprx
else
  vita-make-fself -c build/capture.velf build/psv_translate_capture.suprx
fi
arm-vita-eabi-size build/capture.elf
ls -lh build/psv_translate_capture.suprx
