#ifndef VTO_BROKER_CLIENT_H
#define VTO_BROKER_CLIENT_H
#include "broker_protocol.h"
/* One owner thread and one opened read-only database. */
int vtb_client_open(VtbReply *);
int vtb_client_read(void *,unsigned,uint32_t);
void vtb_client_close(void);
int vtb_client_matches(const char *);
uint32_t vtb_client_size(void);
#endif
