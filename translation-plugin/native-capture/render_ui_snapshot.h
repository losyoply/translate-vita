#ifndef VT_RENDER_UI_SNAPSHOT_H
#define VT_RENDER_UI_SNAPSHOT_H
#include <stdint.h>
#include "prefs.h"
/* Render-thread-owned cache of geometry only; no framebuffer pointers,
 * subtitle pixels, tickets or visibility state. Never wait on a writer. */
#define VT_UI_SNAPSHOT_MAX_US UINT64_C(100000)
typedef struct {
    VtcLayout layout,draft;
    VtcPrefs prefs;
    unsigned selecting,dragging,menu,region,adjusting,gesture_active;
    uint32_t epoch;
    uint64_t stamp;
    unsigned valid;
} VtcUiSnapshot;
static inline void vt_ui_snapshot_clear(VtcUiSnapshot *s){s->valid=0;}
static inline int vt_ui_snapshot_reusable(const VtcUiSnapshot *s,uint32_t epoch,uint64_t now){
    return s->valid&&s->epoch==epoch&&now>=s->stamp&&now-s->stamp<=VT_UI_SNAPSHOT_MAX_US&&
        !s->selecting&&!s->dragging&&!s->menu&&!s->adjusting&&!s->gesture_active&&
        layout_valid(s->layout)&&prefs_valid(s->prefs);
}
#endif
