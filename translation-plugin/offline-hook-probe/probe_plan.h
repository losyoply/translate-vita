/* GPL-3.0. Diagnostic only: no game code is patched. Reuses Rubi's pinned
 * Luna table and placement checks, compiled from a separate upstream checkout. */
#ifndef VTC_OFFLINE_PROBE_PLAN_H
#define VTC_OFFLINE_PROBE_PLAN_H
#include <stdint.h>
#include <string.h>
#include "hook_luna.h"
#include "hook_place.h"

/* Restrict this first probe to the two known versions of one game. A missing
 * or ambiguous version is not permission to try an unversioned site. */
static inline const VjoLunaSite *vtc_probe_site(const char *title, const char *version) {
    if (!title || !version || strcmp(title, "PCSG01157")) return 0;
    uint16_t appv;
    if (!strcmp(version, "01.00")) appv = 0x0100;
    else if (!strcmp(version, "01.01")) appv = 0x0101;
    else return 0;
    const VjoLunaSite *sites = 0, *pick = 0;
    unsigned count = vjo_luna_sites(title, &sites);
    for (unsigned i = 0; i < count; ++i) {
        if (!sites[i].ported || !vjo_luna_version_ok(sites, count, &sites[i], appv)) continue;
        if (pick) return 0; /* never choose between multiple candidates silently */
        pick = &sites[i];
    }
    return pick;
}

static inline int vtc_probe_check(const VjoLunaSite *site, const uint8_t *code,
                                  uint32_t base, uint32_t size, uint32_t *off, int *thumb) {
    if (!site || !code || !off || !thumb || !size) return VJO_PLACE_RANGE;
    *off = vjo_luna_offset(site, base, size);
    *thumb = -1;
    if (*off == VJO_LUNA_NO_OFFSET || *off >= size) return VJO_PLACE_RANGE;
    *thumb = vjo_place_isa(code + *off, size - *off, site->addr);
    if (*thumb < 0) return VJO_PLACE_ENTRY;
    return vjo_place_check(code, size, base, *off, *thumb);
}
#endif
