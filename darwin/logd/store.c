// SPDX-License-Identifier: BSD-2-Clause
// The tracev3 files.  A file: a header chunk, then pairs of a catalog (who logged, subsystem names) and a chunkset (LZ4) of firehose chunks.
// A chunk is {tag u32, subtag u32, length u64, data}, padded to 8.
#include "logd.h"
#include <stdlib.h>
#include <uuid/uuid.h>
#include <dirent.h>
#include <inttypes.h>

#define CHUNKSET_MAX 0x10000
#define FILE_MAX (10u << 20)
#define FILES_KEPT 20

static struct store {
	const char *name;
	int fd; size_t size;
	uint64_t next;			// the number of the next file
	struct buf set;			// the firehose chunks of the chunkset being filled
	struct proc **procs; size_t nprocs;	// who they are from (retained)
	uint64_t first, last;		// mach continuous time of its oldest and newest tracepoint
} stores[STORE_COUNT] = { { "Persist", -1 }, { "Special", -1 }, { "Signpost", -1 } };

static void chunk_add(struct buf *b, uint32_t tag, uint32_t sub, const void *p, size_t n)
{
	buf_u32(b, tag); buf_u32(b, sub); buf_u64(b, n); buf_add(b, p, n); buf_align(b);
}

void boot_uuid(uint8_t uuid[16])
{
	char s[64]; size_t n = sizeof s;
	unsigned v[16] = { 0 };
	if (!sysctlbyname("kern.bootsessionuuid", s, &n, NULL, 0))
		sscanf(s, "%2x%2x%2x%2x-%2x%2x-%2x%2x-%2x%2x-%2x%2x%2x%2x%2x%2x", v, v+1, v+2, v+3, v+4, v+5, v+6, v+7, v+8, v+9, v+10, v+11, v+12, v+13, v+14, v+15);
	for (int i = 0; i < 16; i++) uuid[i] = (uint8_t)v[i];
}

static void zone(uint32_t *bias_minutes, uint32_t *dst)
{
	time_t now = time(NULL);
	struct tm tm;
	localtime_r(&now, &tm);
	*bias_minutes = (uint32_t)(-tm.tm_gmtoff / 60);
	*dst = tm.tm_isdst > 0;
}

// records of {mach continuous time, wall clock}: how `log` turns the times of tracepoints into dates
void timesync_write(void)
{
	struct timeval boot = { 0 }; size_t n = sizeof boot;
	int mib[2] = { CTL_KERN, KERN_BOOTTIME };
	sysctl(mib, 2, &boot, &n, NULL, 0);
	mach_timebase_info_data_t tb; mach_timebase_info(&tb);
	uint32_t bias, dst; zone(&bias, &dst);
	uint8_t uuid[16]; boot_uuid(uuid);
	struct buf b = { 0 };
	buf_u16(&b, 0xbbb0); buf_u16(&b, 0x30); buf_u32(&b, 0); buf_add(&b, uuid, 16); buf_u32(&b, tb.numer); buf_u32(&b, tb.denom);
	buf_u64(&b, (uint64_t)boot.tv_sec * NSEC_PER_SEC + (uint64_t)boot.tv_usec * 1000); buf_u32(&b, bias); buf_u32(&b, dst);
	struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
	buf_u32(&b, 0x207354); buf_u32(&b, 0); buf_u64(&b, mach_continuous_time());
	buf_u64(&b, (uint64_t)ts.tv_sec * NSEC_PER_SEC + ts.tv_nsec); buf_u32(&b, bias); buf_u32(&b, dst);
	// one file per boot, named after the boot uuid's order of appearance
	char path[256];
	snprintf(path, sizeof path, LOG_ROOT "/timesync/%016" PRIx64 ".timesync", (uint64_t)boot.tv_sec);
	int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
	if (fd >= 0) { if (write(fd, b.p, b.len) != (ssize_t)b.len) fprintf(stderr, "logd: cannot write %s\n", path); close(fd); }
	free(b.p);
}

static void header_chunk(struct buf *b)
{
	struct buf h = { 0 };
	mach_timebase_info_data_t tb; mach_timebase_info(&tb);
	uint64_t now = mach_continuous_time();
	uint32_t bias, dst; zone(&bias, &dst);
	char build[16] = "", model[32] = "", tz[48] = "";
	size_t n = sizeof build - 1;
	sysctlbyname("kern.osversion", build, &n, NULL, 0);
	n = sizeof model - 1;
	sysctlbyname("hw.model", model, &n, NULL, 0);
	ssize_t l = readlink("/etc/localtime", tz, sizeof tz - 1);
	if (l < 0) strlcpy(tz, "/var/db/timezone/zoneinfo/UTC", sizeof tz);
	uint8_t uuid[16]; boot_uuid(uuid);
	buf_u32(&h, tb.numer); buf_u32(&h, tb.denom); buf_u64(&h, now); buf_u64(&h, (uint64_t)time(NULL));
	buf_u32(&h, 0); buf_u32(&h, bias); buf_u32(&h, dst); buf_u32(&h, 1);
	buf_u32(&h, 0x6100); buf_u32(&h, 8); buf_u64(&h, now);
	buf_u32(&h, 0x6101); buf_u32(&h, 56); buf_u32(&h, 7); buf_u32(&h, 8); buf_add(&h, build, 16); buf_add(&h, model, 32);
	buf_u32(&h, 0x6102); buf_u32(&h, 24); buf_add(&h, uuid, 16); buf_u32(&h, getpid()); buf_u32(&h, 0);
	buf_u32(&h, 0x6103); buf_u32(&h, 48); buf_add(&h, tz, 48);
	chunk_add(b, 0x1000, 0x11, h.p, h.len);
	free(h.p);
}

static void write_all(struct store *s, const struct buf *b)
{
	if (write(s->fd, b->p, b->len) != (ssize_t)b->len) fprintf(stderr, "logd: write to %s failed\n", s->name ? s->name : "the snapshot");
	s->size += b->len;
}

static void open_file(struct store *s)
{
	char path[256];
	snprintf(path, sizeof path, LOG_ROOT "/%s/%016" PRIx64 ".tracev3", s->name, s->next);
	s->fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (s->fd < 0) { fprintf(stderr, "logd: cannot create %s\n", path); return; }
	s->next++;
	s->size = 0;
	struct buf b = { 0 };
	header_chunk(&b);
	write_all(s, &b);
	free(b.p);
	if (s->next > FILES_KEPT) {
		snprintf(path, sizeof path, LOG_ROOT "/%s/%016" PRIx64 ".tracev3", s->name, s->next - 1 - FILES_KEPT);
		unlink(path);
	}
}

// version.plist: `log` refuses a local store without it.  Version 7 as macOS 26; the salt is the key of private-data hashes.
static void version_write(void)
{
	int fd = open(LOG_ROOT "/version.plist", O_WRONLY | O_CREAT | O_EXCL, 0644);
	if (fd < 0) return;
	uuid_t id;
	uuid_string_t str;
	uint64_t salt;
	uuid_generate_random(id);
	uuid_unparse_upper(id, str);
	arc4random_buf(&salt, sizeof salt);
	dprintf(fd, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		"<plist version=\"1.0\">\n<dict>\n\t<key>Identifier</key>\n\t<string>%s</string>\n"
		"\t<key>Salt</key>\n\t<integer>%" PRIu64 "</integer>\n\t<key>Version</key>\n\t<integer>7</integer>\n</dict>\n</plist>\n", str, salt);
	close(fd);
}

void store_init(void)
{
	mkdir(LOG_ROOT, 0750);
	mkdir(LOG_ROOT "/timesync", 0755);
	mkdir(LOG_ROOT "/HighVolume", 0755);
	mkdir(UUIDTEXT_ROOT, 0755);
	for (int i = 0; i < STORE_COUNT; i++) {
		char path[256];
		snprintf(path, sizeof path, LOG_ROOT "/%s", stores[i].name);
		mkdir(path, 0755);
		DIR *d = opendir(path);
		struct dirent *e;
		while (d && (e = readdir(d))) {
			uint64_t v = strtoull(e->d_name, NULL, 16);
			if (strstr(e->d_name, ".tracev3") && v >= stores[i].next) stores[i].next = v + 1;
		}
		if (d) closedir(d);
	}
	version_write();
	timesync_write();
}

// oldest and newest time of the tracepoints of a chunk
static void chunk_times(const uint8_t *c, uint16_t end, uint64_t *first, uint64_t *last)
{
	uint64_t base; memcpy(&base, c + 8, 8);
	for (size_t off = 16; off + 24 <= end;) {
		uint64_t stamp; memcpy(&stamp, c + off + 16, 8);
		uint64_t t = base + (stamp & 0xffffffffffffull);
		uint16_t n = (uint16_t)(stamp >> 48);
		if (!c[off]) break;
		if (!*first || t < *first) *first = t;
		if (t > *last) *last = t;
		off += (24 + (size_t)n + 7) & ~(size_t)7;
	}
}

static void flush_one(struct store *s);

static void add_chunk(struct store *s, struct proc *p, const uint8_t *c, firehose_chunk_pos_u pos)
{
	uint16_t end = pos.fcp_next_entry_offs, priv = pos.fcp_private_offs;
	if (priv > FIREHOSE_CHUNK_SIZE || priv < end) priv = FIREHOSE_CHUNK_SIZE;
	size_t pub = end - 16, prv = FIREHOSE_CHUNK_SIZE - priv, n = 32 + pub + prv;
	if (s->set.len + n + 24 > CHUNKSET_MAX) flush_one(s);
	size_t i = 0;
	while (i < s->nprocs && s->procs[i] != p) i++;
	if (i == s->nprocs) {
		struct proc **v = realloc(s->procs, (s->nprocs + 1) * sizeof *v);
		if (!v) return;
		s->procs = v;
		s->procs[s->nprocs++] = p;
		p->refs++;
	}
	struct buf *b = &s->set;
	buf_u32(b, 0x6001); buf_u32(b, 0); buf_u64(b, n);
	// process, ttl, collapsed, then the chunk's own position word (public end, private start, stream) and base time
	buf_u64(b, p->uniqueid); buf_u32(b, p->pidversion); buf_u32(b, 0);
	buf_u16(b, end); buf_u16(b, priv); buf_add(b, c + 4, 4); buf_add(b, c + 8, 8);
	buf_add(b, c + 16, pub);
	buf_add(b, c + priv, prv);
	buf_align(b);
	chunk_times(c, end, &s->first, &s->last);
}

static size_t uuid_index(struct buf *uuids, const uint8_t u[16])
{
	for (size_t i = 0; i < uuids->len; i += 16) if (!memcmp(uuids->p + i, u, 16)) return i / 16;
	buf_add(uuids, u, 16);
	return uuids->len / 16 - 1;
}

static uint16_t string_offset(struct buf *strings, const char *s)
{
	for (size_t i = 0; i < strings->len; i += strlen((char *)strings->p + i) + 1) if (!strcmp((char *)strings->p + i, s)) return (uint16_t)i;
	size_t at = strings->len;
	buf_add(strings, s, strlen(s) + 1);
	return (uint16_t)at;
}

static void catalog(struct store *s, struct buf *out, size_t usize)
{
	struct buf uuids = { 0 }, strings = { 0 }, entries = { 0 }, used = { 0 };
	for (size_t i = 0; i < s->nprocs; i++) {
		struct proc *p = s->procs[i];
		uint16_t mu = (uint16_t)uuid_index(&uuids, p->main_uuid), du = (uint16_t)uuid_index(&uuids, p->dsc_uuid);
		buf_u16(&entries, (uint16_t)i); buf_u16(&entries, 0); buf_u16(&entries, mu); buf_u16(&entries, du);
		buf_u64(&entries, p->uniqueid); buf_u32(&entries, p->pidversion); buf_u32(&entries, p->pid); buf_u32(&entries, p->euid);
		buf_u32(&entries, 0); buf_u32(&entries, (uint32_t)p->nimages); buf_u32(&entries, 0);
		for (size_t k = 0; k < p->nimages; k++) {
			buf_u32(&entries, (uint32_t)p->images[k].size); buf_u32(&entries, 0);
			buf_u16(&entries, (uint16_t)uuid_index(&uuids, p->images[k].uuid));
			buf_add(&entries, &p->images[k].load, 6);
		}
		buf_u32(&entries, (uint32_t)p->nsubs); buf_u32(&entries, 0);
		for (size_t k = 0; k < p->nsubs; k++) {
			uint16_t so = string_offset(&strings, p->subs[k].names), co = string_offset(&strings, p->subs[k].names + p->subs[k].sublen);
			buf_u16(&entries, p->subs[k].id); buf_u16(&entries, so); buf_u16(&entries, co);
			buf_u16(&used, so); buf_u16(&used, co);
		}
		buf_align(&entries);
	}
	struct buf c = { 0 };
	uint16_t so = (uint16_t)uuids.len, po, sco;
	struct buf str = { 0 };
	buf_add(&str, strings.p, strings.len);
	buf_align(&str);
	po = (uint16_t)(so + str.len);
	sco = (uint16_t)(po + entries.len);
	buf_u16(&c, so); buf_u16(&c, po); buf_u16(&c, (uint16_t)s->nprocs); buf_u16(&c, sco); buf_u16(&c, 1); buf_u16(&c, 0); buf_u16(&c, 0); buf_u16(&c, 0);
	buf_u64(&c, s->first);
	buf_add(&c, uuids.p, uuids.len);
	buf_add(&c, str.p, str.len);
	buf_add(&c, entries.p, entries.len);
	// the one chunkset that follows: time span, size, LZ4, the processes and strings it names
	buf_u64(&c, s->first); buf_u64(&c, s->last); buf_u32(&c, (uint32_t)usize); buf_u32(&c, 0x100);
	buf_u32(&c, (uint32_t)s->nprocs);
	for (size_t i = 0; i < s->nprocs; i++) buf_u16(&c, (uint16_t)i);
	buf_u32(&c, (uint32_t)(used.len / 2));
	buf_add(&c, used.p, used.len);
	buf_align(&c);
	chunk_add(out, 0x600b, 0x11, c.p, c.len);
	free(c.p); free(str.p); free(uuids.p); free(strings.p); free(entries.p); free(used.p);
}

static void flush_one(struct store *s)
{
	if (!s->set.len) return;
	if (s->name && (s->fd < 0 || s->size > FILE_MAX)) {
		if (s->fd >= 0) close(s->fd);
		open_file(s);
	}
	if (s->fd >= 0) {
		struct buf out = { 0 };
		catalog(s, &out, s->set.len);
		// chunkset: "bv41", uncompressed and compressed size, LZ4 block, "bv4$" (Apple's compression library framing)
		uint8_t *z = malloc(s->set.len + s->set.len / 255 + 32);
		if (z) {
			size_t n = lz4_compress(s->set.p, s->set.len, z);
			struct buf d = { 0 };
			buf_add(&d, "bv41", 4); buf_u32(&d, (uint32_t)s->set.len); buf_u32(&d, (uint32_t)n); buf_add(&d, z, n); buf_add(&d, "bv4$", 4);
			chunk_add(&out, 0x600d, 0x11, d.p, d.len);
			free(d.p); free(z);
			write_all(s, &out);
		}
		free(out.p);
	}
	for (size_t i = 0; i < s->nprocs; i++) proc_release(s->procs[i]);
	s->nprocs = 0;
	s->set.len = 0;
	s->first = s->last = 0;
}

void store_chunk(int which, struct proc *p, const uint8_t *c, firehose_chunk_pos_u pos) { add_chunk(&stores[which], p, c, pos); }

// a tracev3 of its own in a file the caller gave (the live data of `log show` and `log collect`)
struct store *snapshot_open(int fd)
{
	struct store *s = calloc(1, sizeof *s);
	if (!s) return NULL;
	s->fd = fd;
	struct buf b = { 0 };
	header_chunk(&b);
	write_all(s, &b);
	free(b.p);
	return s;
}
void snapshot_chunk(struct store *s, struct proc *p, const uint8_t *c, firehose_chunk_pos_u pos) { add_chunk(s, p, c, pos); }
void snapshot_close(struct store *s)
{
	flush_one(s);
	close(s->fd);
	free(s->procs);
	free(s->set.p);
	free(s);
}

void store_flush(void) { for (int i = 0; i < STORE_COUNT; i++) flush_one(&stores[i]); }
