/* GPL-3.0. Shared AI/Hook subtitle contract. No platform I/O or allocation.
 * All calls and panel reads are serialized by the integration's panel lock.
 * Producers prepare bitmaps outside the lock; display only snapshots/paints.
 * Initialize once per game process, after joining all previous producers. */
#ifndef VTC_HYBRID_STATE_H
#define VTC_HYBRID_STATE_H
#include <stddef.h>
#include <stdint.h>
#include "prefs.h"

typedef enum { VTH_NONE=0,VTH_AI=1,VTH_HOOK=2 } VthSource;
typedef enum { VTH_OFF=0,VTH_AUTO=1,VTH_MANUAL=2,VTH_PAUSED=3 } VthMode;
typedef enum { VTH_IDLE=0,VTH_PENDING=1,VTH_OK=2,VTH_MISSING=3,VTH_FAILED=4,VTH_CANCELLED=5 } VthStatus;
typedef struct {uint32_t id;VthSource source;} VthTicket;
typedef struct {uint32_t id;VthTicket result;} VthReflow;
typedef struct {unsigned w,h,font,pages;size_t bytes;} VthBitmap;
typedef struct {
    uint32_t next_id,dialogue,pack_generation,reflow_id;
    VthTicket pending[3],shown;
    VthStatus status[3];
    VthMode mode;
    unsigned compatible,pack_ready,hook_due,clean,visible;
    VthBitmap bitmap;
} VthState;

void vth_init(VthState *);
/* saved_mode=-1 means no explicit preference. Off persists across pack changes. */
VthMode vth_default_mode(int saved_mode,int compatible,int pack_ready);
/* Generation must identify the selected pack revision, not its row count. */
int vth_configure(VthState *,VthMode,int compatible,int pack_ready,uint32_t generation);
/* Producer supplies a fresh nonzero line identity, after capture dedup. */
int vth_dialogue(VthState *,uint32_t line);
VthTicket vth_ai_manual(VthState *);
VthTicket vth_hook_take(VthState *,int manual);
int vth_cancel(VthState *,VthTicket);
int vth_finish_error(VthState *,VthTicket,VthStatus);
int vth_ai_clean(VthState *,VthTicket,int clean);
/* On success copy validated 1bpp bitmap into the caller's existing panel.
 * Each source validates its own response identity before calling here. */
int vth_publish(VthState *,VthTicket,VthBitmap,const uint8_t *,uint8_t *,size_t);
/* Reflow only replaces the same visible result, and only its latest
 * geometry request; it never wins arbitration or resurrects a closed panel. */
VthReflow vth_reflow_begin(VthState *);
int vth_reflow(VthState *,VthReflow,VthBitmap,const uint8_t *,uint8_t *,size_t);
void vth_hide(VthState *);
int vth_visible(const VthState *);
int vth_ticket_valid(VthTicket);
#endif
