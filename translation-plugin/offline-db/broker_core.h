#ifndef VTO_BROKER_CORE_H
#define VTO_BROKER_CORE_H
#include "broker_protocol.h"
typedef struct {int (*open)(const char *);int (*read)(int,void *,unsigned,uint32_t);int (*size)(int,uint32_t *);int (*close)(int);} VtbIo;
typedef struct {int fd,owner;uint32_t ticket,next,size,generation;char pack[20];} VtbState;
void vtb_init(VtbState *);
void vtb_close(VtbState *,const VtbIo *);
void vtb_run(VtbState *,const VtbIo *,int pid,const VtbRequest *,VtbReply *);
#endif
