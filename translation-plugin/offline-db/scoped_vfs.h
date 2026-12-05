/* GPL-3.0. Restricted SQLite VFS for immutable sources and one private
 * staging database. Not a general-purpose multi-process SQLite VFS. */
#ifndef VTO_SCOPED_VFS_H
#define VTO_SCOPED_VFS_H
int vto_vfs_scope(const char *root,const char *stage_db);
int vto_vfs_last_io(void);
#endif
