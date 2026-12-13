/* GPL-3.0. Site-only capture owner for the unified plugin. No renderer,
 * touch hook, network, SQLite, or worker lifetime management here. */
#ifndef VTC_HYBRID_HOOK_H
#define VTC_HYBRID_HOOK_H
#include <stddef.h>
#include <stdint.h>
#define VTH_CAPTURE_CAP 1537u
/* Worker matcher: ambiguous/error is a terminal rejection, not a miss
 * to which another lossy filter should be applied. */
#define VTH_CALL_REJECT SIZE_MAX
enum {VTH_SITE_OFF=0,VTH_SITE_ACTIVE=1,VTH_SITE_UNSUPPORTED=-1,VTH_SITE_PIN=-2,VTH_SITE_INSTALL=-3,VTH_SITE_BUSY=-4};
int vth_site_open(const char *title);
#ifdef VTH_GENERIC_HOOKS
/* Experimental Rubi CALL fallback. Worker supplies a read-only exact
 * candidate matcher; no SQLite or renderer in the capture callbacks. */
typedef size_t (*VthCallMatch)(void *,char *,size_t);
int vth_call_active(void);
size_t vth_call_poll(char *,size_t,VthCallMatch,void *);
/* Ordered fragment capture, enabled only for a verified built-in site.
 * poll: -1 discontinuity, 0 no event, 1 decoded fragment. */
int vth_fragment_active(void);
int vth_fragment_poll(char *,size_t,size_t *,uint64_t *);
/* Native capture notification: after publication, outside capture lock. */
void vth_native_notify(void);
#endif
size_t vth_site_poll(char *out,size_t cap);
/* Disable observation first. Failed close retains residency and must be
 * retried only by the owner after callbacks quiesce. */
int vth_site_close(void);
#endif
