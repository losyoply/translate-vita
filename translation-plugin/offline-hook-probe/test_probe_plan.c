#include <assert.h>
#include <stdio.h>
#include "probe_plan.h"

int main(void) {
    const VjoLunaSite *base = vtc_probe_site("PCSG01157", "01.00");
    const VjoLunaSite *patch = vtc_probe_site("PCSG01157", "01.01");
    assert(base && base->addr == 0x800608F0u);
    assert(patch && patch->addr == 0x80060980u);
    assert(!vtc_probe_site("PCSG01157", "01.02"));
    assert(!vtc_probe_site("PCSG01157", ""));
    assert(!vtc_probe_site("PCSG00415", "01.00"));
    assert(!vtc_probe_site(0, "01.00"));
    static uint8_t code[0x60000];
    uint32_t off; int thumb;
    assert(vtc_probe_check(base, code, 0x81000000u, 16, &off, &thumb) == VJO_PLACE_RANGE);
    assert(vtc_probe_check(base, code, 0x81000000u, sizeof(code), &off, &thumb) == VJO_PLACE_ENTRY);
    assert(off == 0x5C8F0u);
    assert(vtc_probe_check(patch, code, 0x81000000u, sizeof(code), &off, &thumb) == VJO_PLACE_ENTRY);
    assert(off == 0x5C980u);
    puts("probe-plan: version gates, title gates, offset and unsafe-byte rejection PASS");
    return 0;
}
