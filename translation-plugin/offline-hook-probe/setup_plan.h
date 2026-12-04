#ifndef VTC_PROBE_SETUP_PLAN_H
#define VTC_PROBE_SETUP_PLAN_H
#include "../manager/config_edit.h"
#define VTP_PATH "ux0:data/vitatranslate_offline_probe.suprx"
#define VTP_SECTION "*PCSG01157"

/* Modify exactly one existing game section. Reject duplicate target sections,
 * existing misplaced probe entries, NULs and truncated output. Other bytes
 * remain unchanged. Return 1 for changed, 0 for unchanged, -1 for refusal. */
static inline int vtp_config_plan(const char *in, size_t len, int enable,
                                  char *out, size_t cap, size_t *used) {
    if (!in || !out || !used || !len || len > VTC_CONFIG_MAX || memchr(in, 0, len)) return -1;
    unsigned sections = 0, probes = 0;
    int target = 0;
    size_t insert = 0, remove_start = 0, remove_end = 0;
    for (size_t pos = 0; pos < len;) {
        size_t end = pos;
        while (end < len && in[end] != '\n') ++end;
        if (end < len) ++end;
        const char *s = in + pos; size_t n = end - pos; trim_span(&s, &n);
        if (n && s[0] == '*') {
            target = n == sizeof(VTP_SECTION)-1 && !memcmp(s, VTP_SECTION, n);
            if (target) { if (++sections != 1) return -1; insert = end; }
        } else if (n == sizeof(VTP_PATH)-1 && !memcmp(s, VTP_PATH, n)) {
            if (!target || ++probes != 1) return -1;
            remove_start = pos; remove_end = end;
        }
        pos = end;
    }
    if (sections != 1) return -1;
    *used = 0;
    if ((enable != 0) == (probes != 0)) {
        return append_bytes(out, cap, used, in, len) < 0 ? -1 : 0;
    }
    if (enable) {
        /* A section header without a terminating newline is not changed: it
         * cannot be restored byte-for-byte by removing the inserted line. */
        if (!insert || in[insert-1] != '\n') return -1;
        if (append_bytes(out, cap, used, in, insert) < 0 ||
            append_bytes(out, cap, used, VTP_PATH "\n", sizeof(VTP_PATH)) < 0 ||
            append_bytes(out, cap, used, in + insert, len - insert) < 0) return -1;
    } else if (append_bytes(out, cap, used, in, remove_start) < 0 ||
               append_bytes(out, cap, used, in + remove_end, len - remove_end) < 0) return -1;
    return 1;
}
#endif
