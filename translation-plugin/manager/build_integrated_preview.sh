#!/bin/bash
# I3a: independent development preview, no plugin payload and no taiHEN writes.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OFF="$HERE/../offline-manager"
DB="$HERE/../offline-db"
OUT="${VT_MANAGER_OUT:?}"
mkdir -p "$OUT"
if [[ "${1:-}" == assets ]]; then
  mkdir -p "$OUT/offline"
  (cd "$OUT"; python3 "$HERE/generate_assets.py")
  (cd "$OUT/offline"; VOU_INTEGRATED=1 python3 "$OFF/generate_assets.py")
  cp "$OUT/offline/build/manager_labels.h" "$OUT/build/offline_labels.h"
  exit 0
fi
BEAR="${BEARSSL_DIR:?}"
SQL="${SQLITE_SOURCE:?}"
OBJ="${SQLITE_MANAGER_OBJECT:?}"
catalog_flags=(); catalog_assets=(); catalog_src=()
broker_link=()
if [[ -n "${VT_RELEASE_DIGEST:-}" ]]; then
  [[ "$VT_RELEASE_DIGEST" =~ ^[0-9a-f]{64}$ ]]
  catalog_flags+=("-DVTB_RELEASE_DIGEST=\"$VT_RELEASE_DIGEST\"" -I"${RUBI_SOURCE:?}/include")
  broker_link=(-L"${BROKER_STUBS:?}" -lVitaTranslateOfflineBroker_stub_weak)
fi
if [[ "${VT_TRIAL_CONFIG_EDIT:-0}" == 1 ]]; then
  catalog_flags+=(-DVTC_TRIAL_CONFIG_EDIT)
fi
if [[ "${VT_RELEASE_RC:-0}" == 1 ]]; then
  catalog_flags+=(-DVTC_RELEASE_RC)
  if [[ "${VT_RELEASE_PRE1:-0}" == 1 ]]; then catalog_flags+=(-DVTC_RELEASE_PRE1); fi
  if [[ "${VT_RELEASE_PRE2:-0}" == 1 ]]; then catalog_flags+=(-DVTC_RELEASE_PRE2); fi
  test -f "${VT_RC_PLUGIN:?}"
  test -f "${VT_RC_BROKER:?}"
  if [[ "${VT_RELEASE_PRE2:-0}" == 1 ]]; then
    # A changed payload pair automatically gets fresh immutable paths. Hash
    # the two binary digests, not filenames or the mutable pairing records.
    release_id=$(sha256sum "$VT_RC_PLUGIN" "$VT_RC_BROKER" | awk '{print $1}' | sha256sum | cut -c1-16)
    [[ "$release_id" =~ ^[0-9a-f]{16}$ ]]
    catalog_flags+=("-DVTC_RELEASE_ID=\"$release_id\"")
    printf 'Immutable payload release ID: %s\n' "$release_id"
  fi
  if [[ -n "${VT_RC_EXISTING_I4_SHA256:-}" ]]; then
    [[ "$VT_RC_EXISTING_I4_SHA256" =~ ^[0-9a-f]{64}$ ]]
    catalog_flags+=("-DVT_RC_EXISTING_I4_SHA256=\"$VT_RC_EXISTING_I4_SHA256\"")
  fi
fi
if [[ -n "${VT_HOOK_CATALOG_DIR:-}" ]]; then
  test -f "$VT_HOOK_CATALOG_DIR/hook_catalog.h"
  test -f "$VT_HOOK_CATALOG_DIR/profiles.vjhp"
  catalog_flags+=(-DVOU_HOOK_CATALOG -DVTB_CATALOG_TITLES -I"$VT_HOOK_CATALOG_DIR")
  catalog_assets=(-a "$VT_HOOK_CATALOG_DIR/profiles.vjhp=hooks/profiles.vjhp")
  catalog_src=("$OFF/rule_store.c")
fi
arm-vita-eabi-gcc -std=gnu11 -Os -Wall -Wextra -Werror -DPSV_DESKTOP=1 -DVOU_INTEGRATED -DVTC_INTEGRATED_PREVIEW -DVTO_VITA -DVTO_EMBEDDED_SQLITE "${catalog_flags[@]}" -ffunction-sections -fdata-sections -I"$OUT/build" -I"$BEAR/inc" -I"$SQL" \
  -Wl,-q,-z,nocopyreloc,--gc-sections -o "$OUT/manager.elf" "$HERE/manager.c" "$HERE/admin_client.c" "$OFF/main.c" "$OFF/import_job.c" "$OFF/catalog.c" "${catalog_src[@]}" "$DB/index.c" "$DB/import.c" "$DB/utf8.c" "$DB/scoped_vfs.c" "$OBJ" "$BEAR/build/libbearssl.a" \
  -lSceDisplay_stub -lSceCtrl_stub -lSceTouch_stub -lSceIofilemgr_stub -lSceSysmem_stub -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lScePgf_stub -lSceSysmodule_stub -lSceProcessmgr_stub -lSceNet_stub -lSceAppUtil_stub -ltaihen_stub "${broker_link[@]}" -lm
vita-elf-create "$OUT/manager.elf" "$OUT/manager.velf"
vita-make-fself -c "$OUT/manager.velf" "$OUT/eboot.bin"
if [[ "${VT_RELEASE_RC:-0}" == 1 ]]; then
  ver=01.00; name=VitaTranslate-RC1.vpk
  if [[ "${VT_RELEASE_PRE1:-0}" == 1 ]]; then ver=01.01; name=VitaTranslate-Pre1.vpk; fi
  if [[ "${VT_RELEASE_PRE2:-0}" == 1 ]]; then ver=01.02; name=VitaTranslate-Pre2.vpk; fi
  if [[ "${VT_RELEASE_PRE3:-0}" == 1 ]]; then ver=01.03; name=VitaTranslate-Pre3.vpk; fi
  if [[ "${VT_RELEASE_BETA5:-0}" == 1 ]]; then ver=01.04; name=VitaTranslate-Beta5.vpk; fi
  if [[ "${VT_RELEASE_BETA6:-0}" == 1 ]]; then ver=01.05; name=VitaTranslate-Beta6.vpk; fi
  if [[ "${VT_RELEASE_BETA7:-0}" == 1 ]]; then ver=01.09; name=VitaTranslate-Beta7.vpk; fi
  if [[ "${VT_RELEASE_BETA8_INTEGRATION:-0}" == 1 ]]; then ver=01.12; name=VitaTranslate-Beta8-Integration-Test.vpk; fi
  if [[ "${VT_RELEASE_BETA8_FILTERS:-0}" == 1 ]]; then ver=01.13; name=VitaTranslate-Beta8-CALL-Filters-Test.vpk; fi
  if [[ "${VT_RELEASE_BETA10_STRIDE:-0}" == 1 ]]; then ver=01.14; name=VitaTranslate-Beta10.vpk; fi
  if [[ "${VT_RELEASE_BETA11_VOICE:-0}" == 1 ]]; then ver=01.15; name=VitaTranslate-Beta11.vpk; fi
  if [[ "${VT_RELEASE_BETA12:-0}" == 1 ]]; then ver=01.18; name=VitaTranslate-Beta12.vpk; fi
  if [[ "${VT_RELEASE_BETA13:-0}" == 1 ]]; then ver=01.19; name=VitaTranslate-Beta13.vpk; fi
  if [[ "${VT_RELEASE_BETA14:-0}" == 1 ]]; then ver=01.20; name=VitaTranslate-Beta14.vpk; fi
  if [[ "${VT_RELEASE_BETA15:-0}" == 1 ]]; then ver=01.21; name=VitaTranslate-Beta15.vpk; fi
  if [[ "${VT_RELEASE_BETA16:-0}" == 1 ]]; then ver=01.22; name=VitaTranslate-Beta16.vpk; fi
  if [[ "${VT_RELEASE_BETA17:-0}" == 1 ]]; then ver=01.23; name=VitaTranslate-Beta17.vpk; fi
  if [[ "${VT_RELEASE_BETA18:-0}" == 1 ]]; then ver=01.24; name=VitaTranslate-Beta18.vpk; fi
  if [[ "${VT_RELEASE_BETA19:-0}" == 1 ]]; then ver=01.25; name=VitaTranslate-Beta19.vpk; fi
  if [[ "${VT_RELEASE_BETA20:-0}" == 1 ]]; then ver=01.26; name=VitaTranslate-Beta20.vpk; fi
  if [[ "${VT_RELEASE_BETA21:-0}" == 1 ]]; then ver=01.27; name=VitaTranslate-Beta21.vpk; fi
  if [[ "${VT_RELEASE_BETA22:-0}" == 1 ]]; then ver=01.28; name=VitaTranslate-Beta22.vpk; fi
  vita-mksfoex -s TITLE_ID=VTTR00001 -s APP_VER="$ver" 'Vita Translate' "$OUT/param.sfo"
  vita-pack-vpk -s "$OUT/param.sfo" -b "$OUT/eboot.bin" -a "$OUT/build/icon0.png=sce_sys/icon0.png" "${catalog_assets[@]}" -a "$VT_RC_PLUGIN=rc/plugin.suprx" -a "$VT_RC_BROKER=rc/broker.skprx" "$OUT/$name"
else
  vita-mksfoex -s TITLE_ID=VTUI00001 'Vita Translate Preview' "$OUT/param.sfo"
  vita-pack-vpk -s "$OUT/param.sfo" -b "$OUT/eboot.bin" -a "$OUT/build/icon0.png=sce_sys/icon0.png" "${catalog_assets[@]}" "$OUT/VitaTranslate-Integrated-Preview.vpk"
fi
arm-vita-eabi-size "$OUT/manager.elf"
