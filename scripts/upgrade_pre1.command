#!/bin/bash
# User-operated local exporter; never uploads or modifies an installed App.
set -euo pipefail
cd "$(dirname "$0")"
previous=$(osascript -e 'POSIX path of (choose file with prompt "選擇舊桌面 App 匯出的專屬 VitaTranslate.vpk")') || exit 0
out="$HOME/Desktop/VitaTranslate-Pre1-$(date +%Y%m%d-%H%M%S).vpk"
python3 scripts/upgrade_vpk_pre1.py "$previous" --assets "$PWD/desktop-assets" --out "$out"
open -R "$out"
printf '\n完成。這是私人配對 VPK，請勿公開分享。\n'
