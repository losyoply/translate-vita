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
lookup_src=(); lookup_lib=()
if [[ "${VTC_TRIAL_LOOKUP:-0}" == 1 ]]; then
  DB="$HERE/../offline-db"
  SQL="${SQLITE_SOURCE:?set verified SQLite source directory}"
  test -f "$OUT/sqlite3-lookup.o"
  flags+=(-DVTC_TRIAL_LOOKUP -DVTO_VITA -DVTO_EMBEDDED_SQLITE -I"$SQL")
  lookup_src=("$DB/game_lookup.c" "$DB/index.c" "$DB/utf8.c" "$DB/service.c" "$DB/service_worker.c" "$DB/scoped_vfs.c" "$OUT/sqlite3-lookup.o")
  lookup_lib=(-lSceLibc_stub)
  if [[ "${VTC_TRIAL_BROKER:-0}" == 1 ]]; then
    flags+=(-DVTO_BROKER_CLIENT)
    lookup_src+=("$DB/broker_client.c")
    lookup_lib+=(-L"${BROKER_STUBS:?}" -lVitaTranslateOfflineBroker_stub)
  fi
fi
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -fno-builtin -fshort-wchar -ffunction-sections -fdata-sections \
  "${flags[@]}" \
  -I"$R/core" -I"$R/include" -I"$ASSETS" -nostdlib -Wl,-q,-z,nocopyreloc,--gc-sections,--undefined=module_stop,-e,module_start \
  -o "$OUT/trial.elf" "$HERE/trial.c" "$R/game_ocr/hooks_observer.S" "$R/core/hook_luna.c" "$R/core/hook_place.c" \
  "$R/core/hook_text.c" "$R/core/hook_re.c" "$R/core/hook_stream.c" "$R/core/sfo.c" "$R/shell/libc_shim.c" "${lookup_src[@]}" \
  -lSceDisplay_stub -lSceSysmem_stub -lSceLibKernel_stub -lSceIofilemgr_stub -lSceKernelThreadMgr_stub \
  -lSceAppMgr_stub_weak -lSceKernelModulemgr_stub_weak -ltaihen_stub "${lookup_lib[@]}" -lgcc
vita-elf-create -e "$HERE/trial_exports.yml" "$OUT/trial.elf" "$OUT/trial.velf"
vita-make-fself "$OUT/trial.velf" "$OUT/vitatranslate_offline_trial.suprx"
arm-vita-eabi-size "$OUT/trial.elf"
