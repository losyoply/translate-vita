#ifndef VTO_BROKER_CLIENT_H
#define VTO_BROKER_CLIENT_H
#include "broker_protocol.h"
/* One owner thread and one opened read-only database. */
int vtb_client_open(VtbReply *);
int vtb_client_open_for(const char *title,VtbReply *);
/* Read current-title bounded metadata, not an arbitrary path. */
int vtb_client_profile(int custom,void *out,unsigned cap);
int vtb_client_sc3(void *out,unsigned bytes);
int vtb_client_sfo(unsigned location,void *out,unsigned cap);
int vtb_client_policy(unsigned *mode,unsigned *fuzzy);
int vtb_client_policy_revision(unsigned *mode,unsigned *fuzzy,uint32_t *gen);
int vtb_client_probe(void);
int vtb_client_prefs(uint32_t fields[18],int save);
int vtb_client_read(void *,unsigned,uint32_t);
void vtb_client_close(void);
int vtb_client_matches(const char *);
uint32_t vtb_client_size(void);
#endif
