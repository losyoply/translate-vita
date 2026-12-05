#include <assert.h>
#include <stdio.h>
#include "capture_core.h"

typedef struct {const uint8_t *data; unsigned n; unsigned calls;} Memory;
static unsigned read_memory(void *ud, uint32_t addr, void *dst, unsigned max, unsigned unit) {
    Memory *m = ud; ++m->calls;
    if (addr != 0x12340000u || unit != 1) return 0;
    unsigned n = m->n < max ? m->n : max;
    memcpy(dst, m->data, n); return n;
}
int main(void) {
    VtcOfflineCapture c;
    uint32_t regs[16] = {0}; regs[4] = 0x12340000u;
    /* Synthetic CP932 fixture, not an extracted game line: こんにちは\n世界。 */
    static const uint8_t a[] = {0x82,0xb1,0x82,0xf1,0x82,0xc9,0x82,0xbf,0x82,0xcd,0x0a,0x90,0xa2,0x8a,0x45,0x81,0x42,0};
    static const uint8_t b[] = {0x82,0xa0,0x82,0xe8,0x82,0xaa,0x82,0xc6,0x82,0xa4,0};
    Memory m = {a, sizeof(a), 0};
    char out[VTC_CAPTURE_TEXT_CAP];
    assert(!vtc_capture_init(&c, "PCSG01157", "01.02"));
    assert(vtc_capture_init(&c, "PCSG01157", "01.01"));
    assert(vtc_capture_poll(&c, out, sizeof(out)) == 0);
    assert(vtc_capture_hit(&c, regs, read_memory, &m) == 1);
    assert(m.calls == 1);
    assert(vtc_capture_poll(&c, out, sizeof(out)) && !strcmp(out, "こんにちは世界。"));
    puts(out);
    assert(vtc_capture_poll(&c, out, sizeof(out)) == 0);
    assert(vtc_capture_hit(&c, regs, read_memory, &m) == 0);
    assert(vtc_capture_poll(&c, out, sizeof(out)) == 0);
    m.n = sizeof(a)-1; /* no NUL before the readable memory boundary */
    assert(vtc_capture_hit(&c, regs, read_memory, &m) == -1);
    assert(vtc_capture_poll(&c, out, sizeof(out)) == 0);
    m.data = b; m.n = sizeof(b);
    assert(vtc_capture_hit(&c, regs, read_memory, &m) == 1);
    assert(vtc_capture_poll(&c, out, 8) == 0); /* do not consume event */
    assert(vtc_capture_poll(&c, out, sizeof(out)) && !strcmp(out, "ありがとう"));
    puts(out);
    regs[4] = 0;
    assert(vtc_capture_hit(&c, regs, read_memory, &m) == -1);
    regs[4] = 0x12340000u;
    c.scratch_lock = 1;
    assert(vtc_capture_hit(&c, regs, read_memory, &m) == -1);
    c.scratch_lock = 0;
    c.slot.lock = 1;
    assert(vtc_capture_hit(&c, regs, read_memory, &m) == -1);
    c.slot.lock = 0;
    assert(vtc_capture_poll(&c, out, sizeof(out)) == 0);
    puts("capture-core: 18 assertions PASS; simulated register/memory, not hardware");
    return 0;
}
