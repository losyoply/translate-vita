/* GPL-3.0. Site-only offline text path. Rubi's pinned capture, stream and
 * CP932/filter functions are linked, not copied. No platform hook installation,
 * I/O, allocation or OCR here. The owner initializes before installing a site
 * and destroys only after all callbacks have quiesced. */
#ifndef VTC_OFFLINE_CAPTURE_CORE_H
#define VTC_OFFLINE_CAPTURE_CORE_H
#include "probe_plan.h"
#include "hook_stream.h"

typedef struct {
    const VjoLunaSite *site;
    VjoStreamSlot slot;
    VjoStreamClock clock;
    uint32_t scratch_lock;
    uint8_t scratch[VJO_STREAM_RAW];
    uint32_t seen;
} VtcOfflineCapture;

static inline int vtc_capture_init(VtcOfflineCapture *c, const char *title, const char *version) {
    if (!c) return 0;
    memset(c, 0, sizeof(*c));
    const VjoLunaSite *s = vtc_probe_site(title, version);
    /* This prototype is intentionally restricted to the known full-string
     * CP932 r4 layout; no generic CALL hooks or speculative register reads. */
    if (!s || s->reg != 4 || s->padding || s->encoding != VJO_HOOK_ENC_CP932 ||
        s->func != VJO_LUNA_NONE || s->flags != VJO_LUNA_F_FULL_STRING) return 0;
    c->site = s;
    c->slot.kind = VJO_STREAM_KIND_SITE;
    c->slot.key = s->addr - VJO_LUNA_SEG0 + 1;
    c->slot.site = s;
    return 1;
}

/* A fully terminated string is mandatory for an exact pretranslation lookup.
 * Do not send a clipped CP932 prefix to the lookup layer. */
typedef struct {
    VjoHookRead read;
    void *ud;
    unsigned terminated;
} VtcBoundedRead;
static inline unsigned vtc_read_full(void *ud, uint32_t addr, void *dst, unsigned max, unsigned unit) {
    VtcBoundedRead *r = ud;
    if (!addr || !dst || !max || unit != 1) return 0;
    unsigned n = r->read(r->ud, addr, dst, max, unit);
    if (!n || n > max) return 0;
    const uint8_t *p = dst;
    for (unsigned i = 0; i < n; ++i) {
        if (!p[i]) { r->terminated = 1; return i + 1; }
    }
    return 0;
}

/* Callback-side: a bounded copy via the supplied readable-memory adapter;
 * never waits on the worker or performs decoding/database operations. */
static inline int vtc_capture_hit(VtcOfflineCapture *c, const uint32_t regs[16], VjoHookRead read, void *ud) {
    if (!c || !c->site || !regs || !read) return -1;
    uint32_t expected = 0;
    if (!__atomic_compare_exchange_n(&c->scratch_lock, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return -1;
    unsigned enc = 0;
    VtcBoundedRead r = {read, ud, 0};
    unsigned n = vjo_luna_capture(c->site, regs, vtc_read_full, &r, c->scratch, sizeof(c->scratch), &enc);
    int result = -1;
    if (r.terminated && n && n < sizeof(c->scratch) && enc == VJO_HOOK_ENC_CP932)
        result = vjo_stream_offer(&c->slot, &c->clock, c->scratch, n, enc);
    __atomic_store_n(&c->scratch_lock, 0, __ATOMIC_RELEASE);
    return result;
}

/* Worker-side: publish a newly observed, terminated raw line after Rubi's
 * decoder/filters. The upstream decoder can discard invalid byte sequences;
 * the eventual lookup policy must account for that. A caller must supply the
 * full bounded UTF-8 capacity to avoid clipping the decoded string. */
#define VTC_CAPTURE_TEXT_CAP (VJO_STREAM_RAW * 3u + 1u)
static inline size_t vtc_capture_poll(VtcOfflineCapture *c, char *out, size_t cap) {
    if (!out || !cap) return 0;
    out[0] = 0;
    if (!c || !c->site || cap < VTC_CAPTURE_TEXT_CAP) return 0;
    VjoStreamSnap s;
    if (!vjo_stream_read(&c->slot, 1, 0, &s) || s.seq == c->seen) return 0;
    c->seen = s.seq;
    size_t n = vjo_luna_text(c->site, s.raw, s.n, s.encoding, out, cap);
    n = vjo_hook_clean(out, n);
    return n;
}
#endif
