/* GPL-3.0. The VitaSDK exports these SQLite public C ABI symbols through
 * SceSqlite but its psp2/sqlite.h does not declare them. Only use this ABI
 * in our own user process, after the platform has initialized SQLite. */
#ifndef VTO_SQLITE_ABI_H
#define VTO_SQLITE_ABI_H
#if defined(VTO_EMBEDDED_SQLITE)
#include <sqlite3.h>
#elif defined(VTO_VITA)
typedef struct sqlite3 sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;
typedef void (*sqlite3_destructor_type)(void *);
#define SQLITE_OK 0
#define SQLITE_INTEGER 1
#define SQLITE_TEXT 3
#define SQLITE_ROW 100
#define SQLITE_DONE 101
#define SQLITE_OPEN_READONLY 0x00000001
#define SQLITE_OPEN_READWRITE 0x00000002
#define SQLITE_LIMIT_LENGTH 0
#define SQLITE_LIMIT_SQL_LENGTH 1
#define SQLITE_LIMIT_COLUMN 2
#define SQLITE_LIMIT_EXPR_DEPTH 3
#define SQLITE_TRANSIENT ((sqlite3_destructor_type)-1)
int sqlite3_open_v2(const char *,sqlite3 **,int,const char *);
int sqlite3_close(sqlite3 *);
int sqlite3_exec(sqlite3 *,const char *,int(*)(void *,int,char **,char **),void *,char **);
int sqlite3_prepare_v2(sqlite3 *,const char *,int,sqlite3_stmt **,const char **);
int sqlite3_bind_text(sqlite3_stmt *,int,const char *,int,sqlite3_destructor_type);
int sqlite3_bind_int(sqlite3_stmt *,int,int);
int sqlite3_step(sqlite3_stmt *);
int sqlite3_reset(sqlite3_stmt *);
int sqlite3_clear_bindings(sqlite3_stmt *);
int sqlite3_finalize(sqlite3_stmt *);
int sqlite3_column_type(sqlite3_stmt *,int);
int sqlite3_column_bytes(sqlite3_stmt *,int);
int sqlite3_column_int(sqlite3_stmt *,int);
const unsigned char *sqlite3_column_text(sqlite3_stmt *,int);
int sqlite3_limit(sqlite3 *,int,int);
int sqlite3_initialize(void);
int sqlite3_libversion_number(void);
#else
#include <sqlite3.h>
#endif
#endif
