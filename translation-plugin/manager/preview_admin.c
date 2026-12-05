/* GPL-3.0. Only linked in the read-only UI preview build. The real desktop
 * manager continues to use admin_client.c. No networking in this build. */
#ifndef VTC_OFFLINE_UI_PREVIEW
#error Preview stub must never be linked into a normal release
#endif
#include "admin_client.h"
int admin_request(unsigned action,const char *key,unsigned index,AdminStatus *status){(void)action;(void)key;(void)index;(void)status;return -1;}
void admin_shutdown(void){}
