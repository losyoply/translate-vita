/* GPL-3.0. Restricted SQLite VFS for immutable sources and one private
 * staging database. Not a general-purpose multi-process SQLite VFS. */
#ifndef VTO_SCOPED_VFS_H
#define VTO_SCOPED_VFS_H
#include <stdint.h>
typedef struct {uint64_t read_calls,write_calls,sync_calls,read_bytes,write_bytes,sync_us;} VtoIoStats;
VtoIoStats vto_vfs_stats(void);
uint64_t vto_vfs_now_us(void);
int vto_vfs_flush_stage(void);
int vto_vfs_scope(const char *root,const char *stage_db);
int vto_vfs_readonly(const char *root);
int vto_vfs_last_io(void);
#endif
