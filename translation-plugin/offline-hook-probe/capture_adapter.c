/* GPL-3.0. Translation-unit boundary for the future native hook owner.
 * Compiles on PSV without any Vita APIs; installation is deliberately separate. */
#include "capture_core.h"

int vtc_offline_capture_init(VtcOfflineCapture *c, const char *title, const char *version) {
    return vtc_capture_init(c, title, version);
}
int vtc_offline_capture_hit(VtcOfflineCapture *c, const uint32_t regs[16], VjoHookRead rd, void *ud) {
    return vtc_capture_hit(c, regs, rd, ud);
}
size_t vtc_offline_capture_poll(VtcOfflineCapture *c, char *out, size_t cap) {
    return vtc_capture_poll(c, out, cap);
}
