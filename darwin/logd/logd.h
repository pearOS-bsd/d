// SPDX-License-Identifier: BSD-2-Clause
// logd of pearOS: the shared declarations.  The file formats are those of macOS 26.7.2 (see README.md).
#ifndef PEAR_LOGD_H
#define PEAR_LOGD_H
#include "internal.h"		// libdispatch: firehose chunks and the server interface
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/sysctl.h>
#include <time.h>

// ---- growable buffer
struct buf { uint8_t *p; size_t len, cap; };
void buf_add(struct buf *b, const void *p, size_t n);
void buf_zero(struct buf *b, size_t n);
static inline void buf_u16(struct buf *b, uint16_t v) { buf_add(b, &v, 2); }
static inline void buf_u32(struct buf *b, uint32_t v) { buf_add(b, &v, 4); }
static inline void buf_u64(struct buf *b, uint64_t v) { buf_add(b, &v, 8); }
static inline void buf_align(struct buf *b) { buf_zero(b, (8 - (b->len & 7)) & 7); }

// ---- the processes that log
struct image { uint8_t uuid[16]; uint64_t load, size; };
struct subsystem { uint16_t id; char *names; uint8_t sublen, catlen; };	// names: "sub\0cat\0"
struct proc {
	int refs;
	uint64_t uniqueid;
	uint32_t pidversion, pid, euid;
	uint8_t main_uuid[16], dsc_uuid[16];
	struct image *images; size_t nimages;
	struct subsystem *subs; size_t nsubs;
};
struct proc *proc_create(firehose_client_t fc);
void proc_release(struct proc *p);
void proc_subsystems(struct proc *p, firehose_client_t fc);
void proc_metadata(struct proc *p, const uint8_t *data, size_t len);	// the tracepoints of one metadata chunk

// ---- uuidtext and shared cache strings (/var/db/uuidtext)
int macho_uuid(const char *path, uint8_t uuid[16]);
void uuidtext_write(const char *path, const uint8_t uuid[16]);
void dsc_write_later(const uint8_t uuid[16]);	// once, on a queue of its own (the file takes seconds to make)

// ---- tracev3 files (/var/db/diagnostics)
enum { STORE_PERSIST, STORE_SPECIAL, STORE_SIGNPOST, STORE_COUNT };
void store_init(void);
void store_chunk(int which, struct proc *p, const uint8_t *chunk, firehose_chunk_pos_u pos);
void store_flush(void);
struct store *snapshot_open(int fd);
void snapshot_chunk(struct store *s, struct proc *p, const uint8_t *chunk, firehose_chunk_pos_u pos);
void snapshot_close(struct store *s);
void admin_start(void);		// com.apple.logd.admin
extern pthread_mutex_t logd_lock;

void timesync_write(void);
void boot_uuid(uint8_t uuid[16]);
size_t lz4_compress(const uint8_t *in, size_t n, uint8_t *out);

#define LOG_ROOT "/private/var/db/diagnostics"
#define UUIDTEXT_ROOT "/private/var/db/uuidtext"
#endif
