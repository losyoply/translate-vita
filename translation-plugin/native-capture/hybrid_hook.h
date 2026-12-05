/* GPL-3.0. Site-only capture owner for the unified plugin. No renderer,
 * touch hook, network, SQLite, or worker lifetime management here. */
#ifndef VTC_HYBRID_HOOK_H
#define VTC_HYBRID_HOOK_H
#include <stddef.h>
#include <stdint.h>
#define VTH_CAPTURE_CAP 1537u
enum {VTH_SITE_OFF=0,VTH_SITE_ACTIVE=1,VTH_SITE_UNSUPPORTED=-1,VTH_SITE_PIN=-2,VTH_SITE_INSTALL=-3,VTH_SITE_BUSY=-4};
int vth_site_open(const char *title);
size_t vth_site_poll(char *out,size_t cap);
/* Disable observation first. Failed close retains residency and must be
 * retried only by the owner after callbacks quiesce. */
int vth_site_close(void);
#endif
