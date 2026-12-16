/* The few sqlite3 declarations the store uses (libsqlite3 of the system; prototypes and values are SQLite's).  BSD-2-Clause. */
#ifndef USERNOTIFICATIONSD_SQLITE3_H
#define USERNOTIFICATIONSD_SQLITE3_H
typedef struct sqlite3 sqlite3; typedef struct sqlite3_stmt sqlite3_stmt; typedef long long sqlite3_int64;
#define SQLITE_OK 0
#define SQLITE_ROW 100
#define SQLITE_TRANSIENT ((void (*)(void *))-1)
int sqlite3_open(const char *, sqlite3 **); int sqlite3_close(sqlite3 *); int sqlite3_busy_timeout(sqlite3 *, int);
int sqlite3_exec(sqlite3 *, const char *, int (*)(void *, int, char **, char **), void *, char **);
int sqlite3_prepare_v2(sqlite3 *, const char *, int, sqlite3_stmt **, const char **); int sqlite3_step(sqlite3_stmt *); int sqlite3_finalize(sqlite3_stmt *);
int sqlite3_bind_text(sqlite3_stmt *, int, const char *, int, void (*)(void *)); int sqlite3_bind_blob(sqlite3_stmt *, int, const void *, int, void (*)(void *));
int sqlite3_bind_int64(sqlite3_stmt *, int, sqlite3_int64); int sqlite3_bind_double(sqlite3_stmt *, int, double); int sqlite3_bind_zeroblob(sqlite3_stmt *, int, int);
const unsigned char *sqlite3_column_text(sqlite3_stmt *, int); const void *sqlite3_column_blob(sqlite3_stmt *, int); int sqlite3_column_bytes(sqlite3_stmt *, int);
sqlite3_int64 sqlite3_column_int64(sqlite3_stmt *, int); double sqlite3_column_double(sqlite3_stmt *, int); sqlite3_int64 sqlite3_last_insert_rowid(sqlite3 *);
#endif
