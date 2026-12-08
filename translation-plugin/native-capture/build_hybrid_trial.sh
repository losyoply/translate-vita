#!/bin/bash
# Development-only candidate; no device changes, no official asset replacement.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
DB="$HERE/../offline-db"
R="${RUBI_SOURCE:?}"
OUT="${HYBRID_OUT:?}"
BEAR="${BEARSSL_DIR:?}"
SQL="${SQLITE_SOURCE:?}"
STUBS="${BROKER_STUBS:?}"
[[ "$(git -C "$R" rev-parse HEAD)" == c780e8027553e4afc1ec78f5fe33a7e1ac35b9b1 ]]
test -f "$OUT/hybrid_font_data.inc"
test -f "$OUT/sqlite3-lookup.o"
test -f "$HERE/build/ui_labels.h"
broker_flags=(-DVTO_WEAK_BROKER)
broker_lib=-lVitaTranslateOfflineBroker_stub_weak
hook_src=("$HERE/hybrid_hook.c")
hook_flags=()
if [[ -n "${VT_HOOK_CATALOG_DIR:-}" ]]; then
  test -f "$VT_HOOK_CATALOG_DIR/hook_catalog.h"
  python3 "$HERE/../../scripts/make_stride_glyph_map.py" --out "$OUT/stride_glyph_map.h"
  revision=$(sed -n 's/^#define VT_HOOK_REVISION "\([0-9a-f]*\)"$/\1/p' "$VT_HOOK_CATALOG_DIR/hook_catalog.h")
  [[ "$revision" =~ ^[0-9a-f]{64}$ ]]
  hook_src=("$HERE/hybrid_hook_generic.c" "$R/core/hook_profile.c" "$R/core/hook_sc3.c")
  hook_flags=(-DVTH_GENERIC_HOOKS -DVTB_CATALOG_TITLES -DVJO_EXTERNAL_HOOK_PROFILES "-DVJO_HOOK_DEFINITION_SHA256=\"$revision\"" -I"$VT_HOOK_CATALOG_DIR")
  if [[ "${VT_RELEASE_PRE1:-0}" == 1 ]]; then hook_flags+=(-DVTH_POLICY); fi
  if [[ "${VT_RELEASE_PRE2:-0}" == 1 ]]; then hook_flags+=(-DVTH_PERSIST); fi
fi
# Diagnostic comparison with the exact V6a broker NIDs. Strong import may
# prevent the entire plugin loading if broker is absent. Never ship this flag.
if [[ "${HYBRID_STRONG_BROKER_DIAG:-0}" == 1 ]]; then
  broker_flags=(); broker_lib=-lVitaTranslateOfflineBroker_stub
fi
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -fno-tree-loop-distribute-patterns -fno-builtin -fshort-wchar -ffunction-sections -fdata-sections \
  -DPSV_REMOTE=1 -DPSV_DESKTOP=1 -DVTH_OFFLINE_TRIAL -DVTO_VITA -DVTO_EMBEDDED_SQLITE -DVTO_BROKER_CLIENT "${broker_flags[@]}" "${hook_flags[@]}" \
  -I"$HERE/build" -I"$OUT" -I"$BEAR/inc" -I"$SQL" -I"$R/core" -I"$R/include" \
  -nostdlib -Wl,-q,-z,nocopyreloc,--gc-sections,--undefined=module_stop,--defsym=__sce_headroom=0x1000,-e,module_start -o "$OUT/hybrid.elf" \
  "$HERE/main.c" "$HERE/hybrid_state.c" "${hook_src[@]}" "$HERE/hybrid_text.c" "$HERE/hybrid_font.c" "$HERE/hybrid_local.c" "$HERE/hybrid_libc.c" \
  "$R/game_ocr/hooks_observer.S" "$R/core/hook_luna.c" "$R/core/hook_place.c" "$R/core/hook_text.c" "$R/core/hook_re.c" "$R/core/hook_stream.c" "$R/core/sfo.c" \
  "$DB/game_lookup.c" "$DB/index.c" "$DB/utf8.c" "$DB/service.c" "$DB/service_worker.c" "$DB/scoped_vfs.c" "$DB/broker_client.c" "$OUT/sqlite3-lookup.o" \
  "$BEAR/build/libbearssl.a" -L"$STUBS" "$broker_lib" \
  -lSceDisplay_stub -lSceSysmem_stub -lSceLibKernel_stub -lSceIofilemgr_stub -lSceKernelThreadMgr_stub -lSceSysmodule_stub \
  -lSceAppMgr_stub_weak -lSceKernelModulemgr_stub_weak -lSceNet_stub_weak -ltaihen_stub -lSceLibc_stub -lgcc
vita-elf-create -e "$HERE/exports.yml" "$OUT/hybrid.elf" "$OUT/hybrid.velf"
vita-make-fself "$OUT/hybrid.velf" "$OUT/psv_translate_hybrid_trial.suprx"
arm-vita-eabi-size "$OUT/hybrid.elf"
