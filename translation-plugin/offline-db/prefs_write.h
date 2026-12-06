#ifndef VT_PREFS_WRITE_H
#define VT_PREFS_WRITE_H
#include "broker_protocol.h"
/* The SDK's sync API requires a writable status pointer. A failed or short
 * write is closed without syncing; the other journal slot remains intact. */
static inline int vtb_finish_prefs_write(int fd,const unsigned char *data,unsigned n,
        int (*write_bytes)(int,const void *,unsigned),int (*sync_fd)(int,int *),int (*close_fd)(int)){
    int got=write_bytes(fd,data,n),rc=VTB_IO;
    if(got==(int)n){
        int status=0;
        if(sync_fd(fd,&status)>=0&&status>=0)rc=0;
    }
    if(close_fd(fd)<0)rc=VTB_IO;
    return rc;
}
#endif
