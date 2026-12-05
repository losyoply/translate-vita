/* GPL-3.0. Separate observed runtime version from installed metadata.
 * The one supported trial candidate is 01.01; an unknown runtime version
 * allows read-only inspection, never automatic authorization of a patch. */
#ifndef VTC_TRIAL_VERSION_H
#define VTC_TRIAL_VERSION_H
#include <string.h>
enum { VTC_VER_UNKNOWN, VTC_VER_RUNTIME, VTC_VER_INSTALLED };
static inline int vtc_trial_candidate(const char *version,unsigned source){
    if(source==VTC_VER_UNKNOWN)return 1;
    return version&&!strcmp(version,"01.01");
}
static inline const char *vtc_trial_ver_source(unsigned source){
    switch(source){case VTC_VER_RUNTIME:return "APP0";case VTC_VER_INSTALLED:return "PATCH";default:return "UNKNOWN";}
}
#endif
