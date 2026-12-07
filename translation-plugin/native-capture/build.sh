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

# Optional on-device OCR (VOCR6 in ../local-ocr). Off by default: it needs the
# model files supplied on the card and adds ~5 MB of .bss, so the plain build is
# unchanged unless VTC_LOCAL_OCR=1. VTC_AUTO_OCR=1 also builds the frame-change
# trigger (a file, ux0:data/VitaTranslateOffline/auto-on, enables it at runtime).
# ${x[@]+...} keeps this safe on macOS's bash 3.2 under `set -u`.
LOCAL_FLAGS=(); LOCAL_SRC=(); LOCAL_INC=()
if [[ "${VTC_LOCAL_OCR:-0}" == 1 ]]; then
  LOCAL_FLAGS+=(-DVTC_LOCAL_OCR)
  LOCAL_SRC+=("ocr_bridge.c" "../local-ocr/vocr.c" "../local-ocr/vocr_lines.c")
  LOCAL_INC+=(-I"../local-ocr")
fi
if [[ "${VTC_AUTO_OCR:-0}" == 1 ]]; then LOCAL_FLAGS+=(-DVTC_AUTO_OCR); fi

arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -fno-tree-loop-distribute-patterns \
  "${REMOTE_ARGS[@]}" ${LOCAL_FLAGS[@]+"${LOCAL_FLAGS[@]}"} -Ibuild ${LOCAL_INC[@]+"${LOCAL_INC[@]}"} -I"${TAIHEN_DIR:-$SDK/arm-vita-eabi}/include" -L"${TAIHEN_DIR:-$SDK/arm-vita-eabi}/lib" -nostdlib -Wl,-q,-z,nocopyreloc,-e,module_start -o build/capture.elf main.c hybrid_state.c ${LOCAL_SRC[@]+"${LOCAL_SRC[@]}"} "${REMOTE_LIBS[@]}" \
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
