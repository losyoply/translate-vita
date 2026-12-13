#!/bin/bash
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${HYBRID_TEST_OUT:-$HERE/../../build/integration-i1}"
mkdir -p "$OUT"
"${CC:-cc}" -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -pthread "$HERE/test_render_ui_publish.c" -o "$OUT/test_render_ui_publish"
"$OUT/test_render_ui_publish"
for test in test_hybrid_state test_hybrid_parallel test_hybrid_skip; do
  "${CC:-cc}" -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -pthread "$HERE/hybrid_state.c" "$HERE/$test.c" -o "$OUT/$test"
  "$OUT/$test"
done
for test in test_capture test_layout test_panel test_prefs test_render_guard test_hybrid_button test_call_event_trial test_voice_frame test_haruka_color test_mono_dialogue_00708 test_mono_aot_00708 test_call_source_watch test_menu_cache test_render_ui_snapshot; do
  "${CC:-cc}" -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined "$HERE/$test.c" -o "$OUT/$test"
  "$OUT/$test"
done
