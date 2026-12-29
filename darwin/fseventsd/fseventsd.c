/* fseventsd for pearOS: the FSEvents daemon of macOS 26 (job com.apple.fseventsd, Mach service com.apple.FSEvents).
 * 1. reads the kernel event stream of /dev/fsevents (FSEVENTS_CLONE; record format of xnu bsd/vfs/vfs_fsevents.c copy_out_kfse, bsd/sys/fsevents.h);
 * 2. numbers the events, merges them per path and keeps the per-volume history in <volume>/.fseventsd (gzip files of "3SLD" pages named by the next event id, fseventsd-uuid);
 *    and reports volumes that appear and go (EVFILT_FS), as the Mac does;
 * 3. serves the Mach routines of Apple's FSEvents.framework client (MIG subsystem "f2d" 66000-66006, callback "d2f" 67000), found by decompiling both sides: docs/development/FSEVENTSD.md.
 * Plain C, raw Mach messages, no Apple code.  Usage: fseventsd [-d]   Test input: FSEVENTSD_FEED=/path replaces /dev/fsevents (a file or FIFO of kernel records).
 * Environment: FSEVENTSD_LOG=1 logs to stderr. */
typedef unsigned int u32; typedef unsigned long u64; typedef unsigned char u8; typedef unsigned short u16; typedef int i32; typedef long i64;
#define NULL ((void *)0)
extern u32 bootstrap_port, mach_task_self_;
extern int bootstrap_check_in(u32, const char *, u32 *);
extern int mach_msg(void *, int, u32, u32, u32, u32, u32);
extern void mach_msg_destroy(void *);
extern int mach_port_allocate(u32, u32, u32 *);
extern int mach_port_insert_member(u32, u32, u32);
extern int mach_port_deallocate(u32, u32);
extern int mach_port_mod_refs(u32, u32, u32, i32);
extern int mach_port_request_notification(u32, u32, i32, u32, u32, u32, u32 *);
extern int vm_deallocate(u32, u64, u64);
extern long read(int, void *, unsigned long); extern long write(int, const void *, unsigned long);
extern int open(const char *, int, ...); extern int close(int); extern int ioctl(int, unsigned long, ...);
extern int unlink(const char *); extern int rename(const char *, const char *); extern int mkdir(const char *, int);
extern int usleep(unsigned int); extern int usleep(unsigned int); extern int poll(void *, u32, int); extern int gettimeofday(void *, void *); extern int getuid_(void) __asm("_getuid");
extern int lstat_(const char *, void *) __asm("_lstat$INODE64"); extern int stat_(const char *, void *) __asm("_stat$INODE64");
extern int getfsstat_(void *, int, int) __asm("_getfsstat$INODE64");
extern char *realpath_(const char *, char *) __asm("_realpath$DARWIN_EXTSN");
extern void *opendir(const char *); extern void *readdir_(void *) __asm("_readdir$INODE64"); extern int closedir(void *);
extern void *malloc(unsigned long); extern void *calloc(unsigned long, unsigned long); extern void *realloc(void *, unsigned long); extern void free(void *);
extern void *memmove(void *, const void *, unsigned long); extern void *memcpy(void *, const void *, unsigned long); extern void *memset(void *, int, unsigned long); extern int memcmp(const void *, const void *, unsigned long);
extern unsigned long strlen(const char *); extern int strcmp(const char *, const char *); extern int strncmp(const char *, const char *, unsigned long);
extern char *strrchr(const char *, int); extern unsigned long strlcpy(char *, const char *, unsigned long);
extern int snprintf(char *, unsigned long, const char *, ...); extern unsigned long strtoul(const char *, char **, int);
extern int pthread_create(void *, const void *, void *(*)(void *), void *);
extern int pthread_mutex_lock(void *); extern int pthread_mutex_unlock(void *);
extern char *getenv(const char *); extern void exit(int); extern u32 arc4random(void);
extern int csops(int, u32, void *, unsigned long); extern void *getpwuid(u32); extern int getgrouplist(const char *, int, int *, int *);
extern int statfs_(const char *, void *) __asm("_statfs$INODE64"); extern int access(const char *, int); extern int fsctl(const char *, unsigned long, void *, u32);
extern int setxattr(const char *, const char *, const void *, unsigned long, u32, int);
extern int utimes(const char *, const void *); extern int rmdir(const char *); extern long time(long *); extern int fstat_(int, void *) __asm("_fstat$INODE64");
typedef struct { u32 val[8]; } audit_token_t;	/* passed by value, as libsystem_sandbox takes it */
extern int sandbox_check_by_audit_token(audit_token_t, const char *, int, ...); extern const int SANDBOX_CHECK_NOFOLLOW, SANDBOX_CHECK_NO_REPORT;
extern void *signal(int, void *); extern void *dlopen(const char *, int); extern void *dlsym(void *, const char *);
extern void *acl_init(int); extern int acl_create_entry_np(void **, void **, int); extern int acl_get_flagset_np(void *, void **); extern int acl_clear_flags_np(void *); extern int acl_set_flagset_np(void *, void *);
extern int acl_set_tag_type(void *, int); extern int acl_set_qualifier(void *, const void *); extern int acl_get_permset(void *, void **); extern int acl_clear_perms(void *); extern int acl_add_perm(void *, int);
extern int acl_set_file(const char *, int, void *); extern int acl_free(void *);

/* ---------- constants (xnu bsd/sys/fsevents.h) ---------- */
enum { FSE_CREATE_FILE, FSE_DELETE, FSE_STAT_CHANGED, FSE_RENAME, FSE_CONTENT_MODIFIED, FSE_EXCHANGE, FSE_FINDER_INFO_CHANGED, FSE_CREATE_DIR, FSE_CHOWN,
	FSE_XATTR_MODIFIED, FSE_XATTR_REMOVED, FSE_DOCID_CREATED, FSE_DOCID_CHANGED, FSE_UNMOUNT_PENDING, FSE_CLONE, FSE_ACTIVITY, FSE_MAX_EVENTS, FSE_EVENTS_DROPPED = 999 };
enum { ARG_VNODE = 1, ARG_STRING, ARG_PATH, ARG_INT32, ARG_INT64, ARG_RAW, ARG_INO, ARG_UID, ARG_DEV, ARG_MODE, ARG_GID, ARG_FINFO, ARG_AUDIT_TOKEN, ARG_DONE = 0xb33f };
#define FSEVENTS_CLONE 0x80187301UL
/* flags the daemon sends to the client: the encoding Apple's FSEvents.framework decodes in implementation_callback_rpc (docs/development/FSEVENTSD.md) */
#define W_CREATED 0x1u
#define W_REMOVED 0x2u
#define W_INODEMETA 0x4u
#define W_RENAMED 0x8u
#define W_MODIFIED 0x10u
#define W_FINDERINFO 0x40u
#define W_CREATED_DIR 0x80u
#define W_CHOWN 0x100u
#define W_XATTR 0x200u
#define W_XATTR_REMOVED 0x400u
#define W_CLONED 0x4000u
#define W_LASTHLINK 0x80000u
#define W_HLINK 0x100000u
#define W_OWN 0x200000u
#define W_SYMLINK 0x400000u
#define W_FILE 0x800000u
#define W_DIR 0x1000000u
#define W_MOUNT 0x2000000u
#define W_UNMOUNT 0x4000000u
#define W_HISTORYDONE 0x8000000u
#define W_WRAPPED 0x10000000u
#define W_MUSTSCAN 0x20000000u
#define W_USERDROP 0x40000000u
#define W_KERNDROP 0x80000000u
#define CF_FILEEVENTS 0x10u
#define CF_NODEFER 0x2u
#define CF_IGNORESELF 0x8u
#define CF_MARKSELF 0x20u
/* Apple's merge rule (fseventsd 26.7.2, 0x100005269 and the disk logger created at 0x10000b500): the daemon keeps one entry per (path, inode, "ignores itself" sender) while any
 * consumer still holds it (a client that has not been sent it, or the disk logger); a new event ORs its flags into it, and when nobody holds it any more the flags start from zero.
 * The disk logger is a client with a latency of 30 s (30000000 us), or earlier when its queue is half full: that is the "merge window" seen on a Mac. */
#define LOGGER_MS 30000
#define LOGGER_HALF 2048
#define PRUNE_S 86400		/* the XPC activity com.apple.fseventsd.daily */
#define PRUNE_COOLDOWN_S 604800	/* 0x93a80 */
#define RING 65536
/* a client's queue (fseventsd 0x100011cfd / 0x100005803): 457 slots of which one stays free, 8192 with kFSEventStreamCreateFlagFullHistory; an event that does not fit is dropped and the client
 * gets one UserDropped event.  Messages carry at most 32 events (EVENT_CHUNK) and a send waits 10 s (0x100001c0b). */
#define QUEUE_SLOTS 0x1c9
#define QUEUE_SLOTS_FULLHISTORY 0x2000
#define CF_FULLHISTORY 0x80u
#define CF_EXTENDED 0x40u
#define CF_DOCID 0x100u
#define EVENT_CHUNK 32
#define SEND_GIVE_UP_MS 10000
#define SEND_WAIT_MS 200	/* one thread serves all clients here: it waits this long at most, once, for a client's queue */
#define MAXSTREAM 128

static int logon;
static char *dupstr(const char *s) { unsigned long n = strlen(s) + 1; char *p = malloc(n); if (p) memcpy(p, s, n); return p; }
static void out(const char *s) { write(2, s, strlen(s)); }
static void lg(const char *fmt, u64 a, u64 b) { char t[256]; if (!logon) return; snprintf(t, sizeof t, fmt, a, b); out("fseventsd: "); out(t); out("\n"); }
static u64 now_ms(void) { u64 tv[2]; gettimeofday(tv, NULL); return tv[0] * 1000 + (u32)tv[1] / 1000; }	/* tv_usec is 32 bits: the upper half of the word is not set */
static u64 now_s(void) { u64 tv[2]; gettimeofday(tv, NULL); return tv[0]; }
static u8 mtx[64] = { 0xa7, 0xab, 0xaa, 0x32 };	/* PTHREAD_MUTEX_INITIALIZER of libpthread: signature 0x32AAABA7 */ static void lock(void) { pthread_mutex_lock(mtx); } static void unlock(void) { pthread_mutex_unlock(mtx); }

/* ---------- crc32 of the page header (MSB first, polynomial 0x04c11db7, init 0, no final xor, 0 -> 1: fseventsd 0x100003ecd / 0x100010ed3) ---------- */
static u32 crctab[256];
static void crcinit(void) { u32 i, j, u; for (i = 0; i < 256; i++) { u = i << 24; for (j = 0; j < 8; j++) u = (u & 0x80000000u) ? (u << 1) ^ 0x04c11db7u : u << 1; crctab[i] = u; } }
static u32 pagecrc(const u8 *b, u32 n) { u32 u = 0, i; for (i = 0; i < n; i++) u = (u << 8) ^ crctab[(u8)(b[i] ^ (u >> 24))]; return u + (u == 0); }
static u32 gzcrc32(const u8 *b, u64 n, u32 c) { u32 i, k; c = ~c; for (i = 0; i < n; i++) { c ^= b[i]; for (k = 0; k < 8; k++) c = (c >> 1) ^ (0xedb88320u & (0 - (c & 1))); } return ~c; }

/* ---------- gzip: write with libz (stored blocks without it), read any deflate (own inflate) ---------- */
typedef struct { const u8 *in; u64 n, pos; u32 bit, nb; u8 *out; u64 olen, ocap; int err; } inf_t;
static int getbits(inf_t *s, int need) { u32 v = s->bit; while ((int)s->nb < need) { if (s->pos >= s->n) { s->err = 1; return 0; } v |= (u32)s->in[s->pos++] << s->nb; s->nb += 8; } s->bit = v >> need; s->nb -= need; return v & ((1u << need) - 1); }
typedef struct { u16 count[16], sym[320]; } huff_t;
static void hbuild(huff_t *h, const u8 *len, int n) { int i, offs[16]; memset(h->count, 0, sizeof h->count); for (i = 0; i < n; i++) h->count[len[i]]++; h->count[0] = 0; offs[1] = 0; for (i = 1; i < 15; i++) offs[i + 1] = offs[i] + h->count[i]; for (i = 0; i < n; i++) if (len[i]) h->sym[offs[len[i]]++] = i; }
static int hdec(inf_t *s, huff_t *h) { int code = 0, first = 0, index = 0, len; for (len = 1; len <= 15; len++) { code |= getbits(s, 1); int c = h->count[len]; if (s->err) return -1; if (code - c < first) return h->sym[index + (code - first)]; index += c; first += c; first <<= 1; code <<= 1; } return -1; }
static void oput(inf_t *s, u8 c) { if (s->olen == s->ocap) { s->ocap = s->ocap ? s->ocap * 2 : 65536; s->out = realloc(s->out, s->ocap); if (!s->out) { s->err = 1; return; } } s->out[s->olen++] = c; }
static const u16 lbase[] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258}, lext[] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const u16 dbase[] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577}, dext[] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
static void codes(inf_t *s, huff_t *l, huff_t *d) { int sym; while (!s->err) { sym = hdec(s, l); if (sym < 0) { s->err = 1; return; } if (sym < 256) oput(s, sym); else if (sym == 256) return; else { sym -= 257; if (sym >= 29) { s->err = 1; return; } int len = lbase[sym] + getbits(s, lext[sym]); int ds = hdec(s, d); if (ds < 0 || ds >= 30) { s->err = 1; return; } u64 dist = dbase[ds] + getbits(s, dext[ds]); if (dist > s->olen) { s->err = 1; return; } while (len--) oput(s, s->out[s->olen - dist]); } } }
static void inflate_one(inf_t *s) {
	int last;
	do {
		last = getbits(s, 1); int type = getbits(s, 2);
		if (type == 0) { s->bit = 0; s->nb = 0; if (s->pos + 4 > s->n) { s->err = 1; return; } u32 len = s->in[s->pos] | s->in[s->pos + 1] << 8; s->pos += 4; if (s->pos + len > s->n) { s->err = 1; return; } while (len--) oput(s, s->in[s->pos++]); }
		else if (type == 1) { static huff_t l, d; static int init; if (!init) { u8 ln[320]; int i; for (i = 0; i < 144; i++) ln[i] = 8; for (; i < 256; i++) ln[i] = 9; for (; i < 280; i++) ln[i] = 7; for (; i < 288; i++) ln[i] = 8; hbuild(&l, ln, 288); for (i = 0; i < 30; i++) ln[i] = 5; hbuild(&d, ln, 30); init = 1; } codes(s, &l, &d); }
		else if (type == 2) { static const u8 ord[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15}; u8 ln[320]; huff_t lc, l, d; int nl = getbits(s, 5) + 257, nd = getbits(s, 5) + 1, nc = getbits(s, 4) + 4, i; if (nl > 286 || nd > 30) { s->err = 1; return; }
			memset(ln, 0, sizeof ln); for (i = 0; i < nc; i++) ln[ord[i]] = getbits(s, 3); hbuild(&lc, ln, 19); i = 0;
			while (i < nl + nd && !s->err) { int sym = hdec(s, &lc); if (sym < 0) { s->err = 1; return; } if (sym < 16) ln[i++] = sym; else { int rep, v = 0; if (sym == 16) { if (!i) { s->err = 1; return; } v = ln[i - 1]; rep = 3 + getbits(s, 2); } else if (sym == 17) rep = 3 + getbits(s, 3); else rep = 11 + getbits(s, 7); if (i + rep > nl + nd) { s->err = 1; return; } while (rep--) ln[i++] = v; } }
			hbuild(&l, ln, nl); hbuild(&d, ln + nl, nd); codes(s, &l, &d); }
		else { s->err = 1; return; }
	} while (!last && !s->err);
	s->bit = 0; s->nb = 0;
}
/* gunzip a whole buffer (several members): returns malloc'd data, *len; NULL on error */
static u8 *gunzip(const u8 *b, u64 n, u64 *len) {
	inf_t s; memset(&s, 0, sizeof s); s.in = b; s.n = n;
	while (s.pos + 18 <= n) { if (b[s.pos] != 0x1f || b[s.pos + 1] != 0x8b || b[s.pos + 2] != 8) { s.err = 1; break; } u8 fl = b[s.pos + 3]; s.pos += 10;
		if (fl & 4) { u32 x = b[s.pos] | b[s.pos + 1] << 8; s.pos += 2 + x; } if (fl & 8) { while (s.pos < n && b[s.pos++]) ; } if (fl & 16) { while (s.pos < n && b[s.pos++]) ; } if (fl & 2) s.pos += 2;
		inflate_one(&s); if (s.err) break; s.pos += 8; }
	if (s.err && !s.olen) { free(s.out); return NULL; }
	*len = s.olen; return s.out ? s.out : malloc(1);
}
/* libz of the Mac (in the dyld cache): the pages are compressed as Apple's are; weak, a system without it writes stored blocks, which every reader takes */
typedef struct { const u8 *next_in; u32 avail_in; u64 total_in; u8 *next_out; u32 avail_out; u64 total_out; const char *msg; void *state, *zalloc, *zfree, *opaque; int data_type; u64 adler, reserved; } zs_t;
extern int deflateInit2_(zs_t *, int level, int method, int windowBits, int memLevel, int strategy, const char *version, int size) __attribute__((weak_import));
extern int deflate(zs_t *, int flush) __attribute__((weak_import));
extern int deflateEnd(zs_t *) __attribute__((weak_import));
static u8 *gzip_stored(const u8 *d, u64 n, u64 *len);
static u8 *gzip_page(const u8 *d, u64 n, u64 *len) {
	zs_t z; u64 cap = n + n / 1000 + 128; u8 *p; int rc;
	memset(&z, 0, sizeof z);
	if (!deflateInit2_ || deflateInit2_(&z, -1, 8, 15 + 16 /* a gzip member */, 8, 0, "1.2.12", (int)sizeof z) != 0) return gzip_stored(d, n, len);
	if (!(p = malloc(cap))) { deflateEnd(&z); return NULL; }
	z.next_in = d; z.avail_in = (u32)n; z.next_out = p; z.avail_out = (u32)cap; rc = deflate(&z, 4 /* Z_FINISH */); deflateEnd(&z);
	if (rc != 1 /* Z_STREAM_END */) { free(p); return gzip_stored(d, n, len); }
	*len = z.total_out; return p;
}
static u8 *gzip_stored(const u8 *d, u64 n, u64 *len) {
	u64 nblk = (n + 65534) / 65535 + (n == 0), i, o = 0; u8 *p = malloc(10 + nblk * 5 + n + 8); u32 c = gzcrc32(d, n, 0);
	if (!p) return NULL; p[0] = 0x1f; p[1] = 0x8b; p[2] = 8; memset(p + 3, 0, 6); p[9] = 3; o = 10;
	for (i = 0; i < nblk || (n == 0 && i == 0); i++) { u64 k = n - i * 65535; if (k > 65535) k = 65535; p[o++] = (i + 1 == nblk); p[o++] = k & 255; p[o++] = k >> 8; p[o++] = ~k & 255; p[o++] = (~k >> 8) & 255; memcpy(p + o, d + i * 65535, k); o += k; }
	memcpy(p + o, &c, 4); o += 4; u32 isz = (u32)n; memcpy(p + o, &isz, 4); o += 4; *len = o; return p;
}

/* ---------- events and the merged log (one entry per path, merged while it is younger than MERGE_MS) ---------- */
typedef struct { u64 id, ino, eno; u32 flags, docid, pid; u32 dev; char *path; } ent_t;
static ent_t ring[RING]; static u64 nextid = 1; static u32 ringhead;			/* ring[(head-1)] is the newest */
static u64 lastid(void) { return nextid - 1; }
static u64 nexteno = 1; static u32 pagedhead;		/* entry numbers; ring entries below pagedhead were taken by the disk logger */

typedef struct { u32 dev; char mnt[1024]; char uuid[37]; char dir[1100]; int ignored, nolog, nomtime; u8 *page; u32 plen, pcap; u64 pmax; u64 filebytes; char curfile[1200]; u64 curmax; } vol_t;
static vol_t vols[16]; static int nvols;

static void rescan_mounts(void) {
	static u8 buf[2168 * 64]; int n = getfsstat_(buf, sizeof buf, 2), i;
	for (i = 0; i < n; i++) { u8 *e = buf + (u64)i * 2168; u32 dev = *(u32 *)(e + 48); const char *mnt = (const char *)(e + 88), *fs = (const char *)(e + 72); int j; for (j = 0; j < nvols; j++) if (vols[j].dev == dev) break;
		if (j == nvols) { if (nvols == 16) continue; if (!strcmp(mnt, "/") && getenv("FSEVENTSD_NO_ROOT_SKIP") == NULL) { int q; for (q = 0; q < n; q++) if (!strcmp((const char *)(buf + (u64)q * 2168 + 88), "/System/Volumes/Data")) break; if (q < n) continue; } if (!strcmp(fs, "devfs") || !strcmp(fs, "autofs") || !strcmp(fs, "fdescfs")) continue; memset(&vols[j], 0, sizeof vols[j]); vols[j].dev = dev; nvols++; strlcpy(vols[j].mnt, mnt, sizeof vols[j].mnt); } }
}
static void uuid_make(char *o) { u8 b[16]; u32 i; for (i = 0; i < 4; i++) { u32 r = arc4random(); memcpy(b + i * 4, &r, 4); } b[6] = (b[6] & 15) | 0x40; b[8] = (b[8] & 0x3f) | 0x80; snprintf(o, 37, "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X", b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]); }
static int hexname(const char *n, u64 *v);
extern void qsort(void *, unsigned long, unsigned long, int (*)(const void *, const void *));
static void unlink_logs(const char *dir) {
	void *d = opendir(dir); u8 *de; if (!d) return;
	while ((de = readdir_(d))) { u64 nm; if (hexname((char *)de + 21, &nm)) { char f[1400]; snprintf(f, sizeof f, "%s/%s", dir, (char *)de + 21); unlink(f); } }
	closedir(d);
}
/* the ACL Apple puts on its log directory and config file (fseventsd 0x100008e03): group:everyone allow readextattr */
static void set_acl(const char *path) {
	static const u8 everyone[16] = {0xab, 0xcd, 0xef, 0xab, 0xcd, 0xef, 0xab, 0xcd, 0xef, 0xab, 0xcd, 0xef, 0, 0, 0, 0x0c};
	void *acl = acl_init(1), *e = NULL, *fl = NULL, *ps = NULL;
	if (!acl) return;
	if (acl_create_entry_np(&acl, &e, 0) || acl_get_flagset_np(e, &fl) || acl_clear_flags_np(fl) || acl_set_flagset_np(e, fl) || acl_set_tag_type(e, 1 /* ACL_EXTENDED_ALLOW */) ||
	    acl_set_qualifier(e, everyone) || acl_get_permset(e, &ps) || acl_clear_perms(ps) || acl_get_permset(e, &ps) || acl_add_perm(ps, 1 << 9 /* ACL_READ_EXTATTRIBUTES */) ||
	    acl_set_file(path, 0x100 /* ACL_TYPE_EXTENDED */, acl))
		lg("ACL not set on the log directory", 0, 0);
	acl_free(acl);
}
static void uuid_write(vol_t *v) {
	char p[1300]; int fd; snprintf(p, sizeof p, "%s/fseventsd-uuid", v->dir); uuid_make(v->uuid); unlink(p); fd = open(p, 0x601, 0600); if (fd >= 0) { write(fd, v->uuid, 36); close(fd); }
}
/* Is the history on disk still the history of this volume?  (fseventsd 0x100008599, check_vol_last_mod_time.)  HFSIOC_GET_MOUNT_TIME and HFSIOC_GET_LAST_MTIME (the time the volume was last
 * written before this mount) against the ctime of fseventsd-uuid, which the daemon touches when it lets go of a volume.  Kept: the volume was not written more than 2 minutes after that touch,
 * and either it was mounted less than 2 minutes ago or the touch is younger than 6 s (the daemon was restarted).  Otherwise something was changed while nobody logged: the old logs are removed
 * and the volume gets a new UUID (Apple also sends the analytics event com.apple.fseventsd.resetlogs; pearOS collects none).  A file system without the two requests keeps no history across mounts. */
#define HFSIOC_GET_MOUNT_TIME 0x40046812UL
#define HFSIOC_GET_LAST_MTIME 0x40046813UL
static void uuid_write(vol_t *v);
static void check_vol_last_mod_time(vol_t *v) {
	char p[1300]; u8 st[144]; u16 mode; u32 mounted_at = 0, written = 0; long now, touched; int fd;
	snprintf(p, sizeof p, "%s/.ramdisk-boot-done", v->mnt[1] ? v->mnt : "");
	if ((fd = open(p, 0x20000000)) >= 0) { int gone = !unlink(p); close(fd); if (gone) return; }
	snprintf(p, sizeof p, "%s/fseventsd-uuid", v->dir);
	if ((fd = open(p, 0x20000000 /* O_NOFOLLOW_ANY */)) < 0) return;
	if (fstat_(fd, st)) { close(fd); return; }
	memcpy(&mode, st + 4, 2); if ((mode & 0170000) != 0100000) { close(fd); return; }
	memcpy(&touched, st + 64, 8); now = time(NULL);
	if (fsctl(p, HFSIOC_GET_MOUNT_TIME, &mounted_at, 0) || fsctl(p, HFSIOC_GET_LAST_MTIME, &written, 0)) v->nomtime = 1;
	else if (((long)written <= touched || (long)written - touched < 120) && (now - (long)mounted_at < 120 || now - touched < 6)) { close(fd); return; }
	close(fd);
	lg("event logs out of sync with volume (written %ld, last touched %ld): destroying old logs", written, touched);
	unlink_logs(v->dir); uuid_write(v);
}
/* the daemon lets go of a volume (unmount approval, shutdown; fseventsd 0x10000d8d7): the touch that check_vol_last_mod_time compares with; history that could not be checked at the next mount is removed */
static void vol_close(vol_t *v) {
	char p[1300]; if (!v->dir[0] || v->ignored) return;
	snprintf(p, sizeof p, "%s/fseventsd-uuid", v->dir); utimes(p, NULL);
	if (v->nomtime) { unlink_logs(v->dir); unlink(p); snprintf(p, sizeof p, "%s/fseventsd-config", v->dir); unlink(p); rmdir(v->dir); v->ignored = 1; }
}
/* the check of the log files at the first use of a volume (fseventsd 0x100002f04, "Log files out of order"): only when their names span 2^31 ids or more; in the order of the names no file may
 * have an older ctime than the one before it (empty files do not count), else all logs go */
static int id_cmp(const void *a, const void *b) { u64 x = *(const u64 *)a, y = *(const u64 *)b; return x < y ? -1 : x > y; }
static int logs_in_order(const char *dir) {
	void *d = opendir(dir); u8 *de, st[144]; u64 *ids = NULL, nm, size; long prev = 0, ct; int n = 0, cap = 0, i, ok = 1; if (!d) return 1;
	while ((de = readdir_(d))) if (hexname((char *)de + 21, &nm)) { if (n == cap) ids = realloc(ids, (cap += 100) * 8); ids[n++] = nm; }
	closedir(d);
	if (n > 1) qsort(ids, n, 8, id_cmp);
	if (n > 1 && ids[n - 1] - ids[0] >= 0x80000000UL) for (i = 0; i < n && ok; i++) {
		char f[1400]; snprintf(f, sizeof f, "%s/%016lx", dir, ids[i]);
		if (lstat_(f, st)) { ok = 0; break; }
		memcpy(&ct, st + 64, 8); memcpy(&size, st + 96, 8);
		if (!size) continue;
		if (ct < prev) { lg("Log files out of order (%ld < %ld)", ct, prev); ok = 0; }
		prev = ct;
	}
	free(ids); return ok;
}
/* creates the log directory.  A root volume that cannot be written (read-only) keeps its log in /private/var/db/fseventsd instead ("Use fallback log directory for read only root fs") */
static const char *fallback_dir = "/private/var/db/fseventsd";
static int make_log_dir(vol_t *v, int root) {
	u8 st[144]; int have = !lstat_(v->dir, st);
	if (have && (!root || !access(v->dir, 2 /* W_OK */))) return 0;
	if (!have && !mkdir(v->dir, 0700)) { set_acl(v->dir); return 0; }
	if (!root) return -1;
	strlcpy(v->dir, fallback_dir, sizeof v->dir);
	if (!lstat_(v->dir, st)) return 0;
	if (mkdir(v->dir, 0700)) return -1;
	set_acl(v->dir); return 0;
}
static int vol_open(vol_t *v) {		/* creates <mnt>/.fseventsd and fseventsd-uuid as Apple's does; ignore / no_log marker files are honoured */
	u8 st[144]; char p[1300]; int fd;
	if (v->dir[0]) return 0;
	snprintf(v->dir, sizeof v->dir, "%s%s.fseventsd", v->mnt, v->mnt[1] ? "/" : "");
	snprintf(p, sizeof p, "%s/ignore", v->dir); if (!lstat_(p, st)) { v->ignored = 1; return 0; }
	snprintf(p, sizeof p, "%s/no_log", v->dir); if (!lstat_(p, st)) v->nolog = 1;
	if (make_log_dir(v, !strcmp(v->mnt, "/") || !strcmp(v->mnt, "/System/Volumes/Data"))) { v->ignored = 1; return -1; }
	snprintf(p, sizeof p, "%s/fseventsd-uuid", v->dir); fd = open(p, 0, 0);
	if (fd >= 0) { long n = read(fd, v->uuid, 36); close(fd); if (n != 36) v->uuid[0] = 0; else v->uuid[36] = 0; }
	if (v->uuid[0] && !logs_in_order(v->dir)) v->uuid[0] = 0;
	if (v->uuid[0]) check_vol_last_mod_time(v);
	else { u32 t = 0; unlink_logs(v->dir); uuid_write(v); v->nomtime = fsctl(v->mnt, HFSIOC_GET_MOUNT_TIME, &t, 0) != 0; }	/* logs without a readable UUID are of another history ("Failed to load UUID.  Removing all old log files") */
	return 0;
}
static vol_t *vol_for(u32 dev, int create) {
	int i; for (i = 0; i < nvols; i++) if (vols[i].dev == dev) { vol_open(&vols[i]); return &vols[i]; }
	if (!create) return NULL; rescan_mounts(); for (i = 0; i < nvols; i++) if (vols[i].dev == dev) { vol_open(&vols[i]); return &vols[i]; }
	return NULL;
}
static const char *volrel(vol_t *v, const char *p) { unsigned long m = strlen(v->mnt); if (m > 1 && !strncmp(p, v->mnt, m) && (p[m] == '/' || !p[m])) p += m; while (*p == '/') p++; return p; }

/* page: records path\0 id(8) flags(4) ino(8) docid(4); header "3SLD" crc32 length (le) */
static void page_add(vol_t *v, ent_t *e) {
	const char *rp = volrel(v, e->path); u32 need = strlen(rp) + 1 + 24;
	if (v->plen + need > 0x3ffff || !v->page) { if (v->page && v->plen > 12) { /* flushed by the caller */ } }
	if (v->pcap < v->plen + need + 16) { v->pcap = (v->plen + need + 16) * 2; if (v->pcap < 0x40000) v->pcap = 0x40000; v->page = realloc(v->page, v->pcap); }
	if (!v->plen) { memcpy(v->page, "3SLD", 4); memset(v->page + 4, 0, 8); v->plen = 12; }
	u8 *p = v->page + v->plen; memcpy(p, rp, need - 24); p += need - 24; memcpy(p, &e->id, 8); memcpy(p + 8, &e->flags, 4); memcpy(p + 12, &e->ino, 8); memcpy(p + 20, &e->docid, 4); v->plen += need;
	if (e->id > v->pmax) v->pmax = e->id;
}
static void page_flush(vol_t *v) {
	char np[1300]; int fd; u64 gl; u8 *gz;
	if (!v->plen || v->nolog || v->ignored) { v->plen = 0; return; }
	memcpy(v->page + 8, &v->plen, 4); u32 z = 0; memcpy(v->page + 4, &z, 4); u32 c = pagecrc(v->page, v->plen); memcpy(v->page + 4, &c, 4);
	gz = gzip_page(v->page, v->plen, &gl); if (!gz) return;
	if (!v->curfile[0] || v->filebytes >= 0x400000) { snprintf(v->curfile, sizeof v->curfile, "%s/%016lx", v->dir, v->pmax + 1); v->filebytes = 0; }
	fd = open(v->curfile, 0x209, 0600);	/* O_WRONLY|O_CREAT|O_APPEND */
	if (fd >= 0) { write(fd, gz, gl); close(fd); v->filebytes += v->plen; snprintf(np, sizeof np, "%s/%016lx", v->dir, v->pmax + 1); if (strcmp(np, v->curfile)) { rename(v->curfile, np); strlcpy(v->curfile, np, sizeof v->curfile); } }
	free(gz); v->plen = 0;
}

/* ---------- streams ---------- */
typedef struct { u64 id, eno; u32 flags; char *path; u64 ino; u32 docid; } pend_t;
typedef struct { int used; u32 d2f, priv, pid, uid, dev; u32 flags; u64 since; double latency; int np, nx; char *paths[64], *excl[64]; int filter, ngroups; int groups[64]; audit_token_t token; int history, live, dropped; u64 dropped_id, blocked_ms, queued_id; pend_t *pend; int npend, cpend; u64 firstms, lastsend, lastdelivered; int historydone_sent; } stream_t;
static stream_t streams[MAXSTREAM]; static u32 pset;

static const u8 ndr[8] = {0, 0, 0, 0, 1, 0, 0, 0};
static int under(const char *p, const char *root) { unsigned long n = strlen(root); while (n > 1 && root[n - 1] == '/') n--; if (n == 1 && root[0] == '/') return 1; return !strncmp(p, root, n) && (p[n] == '/' || p[n] == 0); }
static int send_batch(stream_t *s, pend_t *pe, int n) {
	u32 wait = s->blocked_ms ? 0 : SEND_WAIT_MS;
	lg("send at ms %ld (%ld events)", now_ms() % 100000, n);
	u32 *off = malloc(4 * n + 4), *fl = malloc(4 * n + 4); u64 *ids = malloc(8 * n + 8); u64 tot = 0; int i; char *blob; u8 m[128]; u32 *w = (u32 *)m; u64 z;
	unsigned long tail = (s->flags & CF_DOCID) ? 12 : (s->flags & CF_EXTENDED) ? 8 : 0;
	for (i = 0; i < n; i++) tot += strlen(pe[i].path) + 1 + tail;
	blob = malloc(tot + 1); tot = 0;
	for (i = 0; i < n; i++) { unsigned long l = strlen(pe[i].path) + 1; off[i] = tot; memcpy(blob + tot, pe[i].path, l);
		if (tail) memcpy(blob + tot + l, &pe[i].ino, 8);	/* the client takes a file id and a document id from after the path's NUL */
		if (tail == 12) memcpy(blob + tot + l + 8, &pe[i].docid, 4);
		tot += l + tail; fl[i] = pe[i].flags; ids[i] = pe[i].id; }
	lg("deliver batch of %ld events (blob %ld bytes)", n, tot);
	if (logon) for (i = 0; i < n; i++) { char t[1300]; snprintf(t, sizeof t, "   [%d] id %lu flags 0x%x off %u %s\n", i, (unsigned long)ids[i], fl[i], off[i], blob + off[i]); out(t); }
	memset(m, 0, sizeof m);
	w[0] = 0x80000013; w[1] = 0x78; w[2] = s->d2f; w[3] = 0; w[5] = 67000; w[6] = 4;
	void *ptr[4] = { off, fl, ids, blob }; u32 sz[4] = { 4 * n, 4 * n, 8 * n, (u32)tot };
	for (i = 0; i < 4; i++) { u32 *d = w + 7 + i * 4; z = (u64)ptr[i]; memcpy(d, &z, 8); d[2] = 0x01000100; d[3] = sz[i]; }
	memcpy(m + 92, ndr, 8); w[25] = n; w[26] = n; w[27] = n; w[28] = n; w[29] = (u32)tot;
	int kr = mach_msg(m, 0x11 /* SEND | SEND_TIMEOUT */, 0x78, 0, 0, wait, 0);	/* a short wait lets a client that is reading take the next message; one that is not is tried again by the ticker without waiting */
	if (kr) { lg("send to client failed 0x%lx (%ld events)", (u64)kr, n);
		if (kr == 0x10000004 || kr == 0x10000003) { if ((w[0] & 0x1f00) == 0x1100) mach_port_deallocate(mach_task_self_, w[3]); mach_msg_destroy(m); } }	/* the rights came back (0x100013cca) */
	else for (i = 0; i < n; i++) if (pe[i].id > s->lastdelivered) s->lastdelivered = pe[i].id;
	free(off); free(fl); free(ids); free(blob);
	return kr;
}
static void take(stream_t *s, int n) {	/* the first n pending events are gone */
	int i; for (i = 0; i < n; i++) { if (s->history) s->history--; else if (s->live) s->live--; free(s->pend[i].path); }
	memmove(s->pend, s->pend + n, (u64)(s->npend - n) * sizeof *s->pend); s->npend -= n;
}
/* send what is queued, at most EVENT_CHUNK events a message and HistoryDone alone (the client clears its history wait only for a batch of exactly one HistoryDone event, implementation_callback_rpc);
 * a UserDropped event (path: the first watched path, id: the first event that was lost) goes before the rest (0x10000fc10) */
static void stream_flush(stream_t *s) {
	if (s->dropped && s->np) {
		pend_t d = { s->dropped_id, 0, W_USERDROP, s->paths[0], 0, 0 }; int kr = send_batch(s, &d, 1);
		if (!kr) { s->dropped = 0; s->dropped_id = 0; }	/* not delivered: it stays announced, the queued events are tried anyway (client_buffer_flush 0x1000137e6) */
	}
	while (s->npend) {
		int n = 0, kr;
		while (n < s->npend && n < EVENT_CHUNK) { if (s->pend[n].flags & W_HISTORYDONE) { if (!n) n = 1; break; } n++; }
		kr = send_batch(s, s->pend, n);
		if (kr == 0x10000004) {	/* the client does not take its messages: after 10 s these events are lost, as for Apple's blocking send */
			if (!s->blocked_ms) s->blocked_ms = now_ms();
			if (now_ms() - s->blocked_ms < SEND_GIVE_UP_MS) return;
			if (!s->dropped) { s->dropped = 1; s->dropped_id = s->pend[0].id; }
		}
		s->blocked_ms = 0; take(s, n); s->lastsend = now_ms();
	}
	s->firstms = 0;
}
/* one event per log entry (eno); without one (history, directory level) per path.  Nothing merges with what stands before a HistoryDone */
static void stream_queue(stream_t *s, u64 id, u32 flags, const char *path, u64 eno, u64 ino, u32 docid) {
	int i;
	if (!(flags & W_HISTORYDONE)) for (i = s->npend - 1; i >= 0 && !(s->pend[i].flags & W_HISTORYDONE); i--) if (eno ? s->pend[i].eno == eno : !strcmp(s->pend[i].path, path)) { s->pend[i].flags |= flags; if (id > s->pend[i].id) s->pend[i].id = id; if (id > s->queued_id) s->queued_id = id; if (ino) s->pend[i].ino = ino; if (docid) s->pend[i].docid = docid; return; }
	if (s->historydone_sent && s->live >= ((s->flags & CF_FULLHISTORY) ? QUEUE_SLOTS_FULLHISTORY : QUEUE_SLOTS) - 1) { if (!s->dropped) { s->dropped = 1; s->dropped_id = id; } return; }
	if (s->npend == s->cpend) { s->cpend = s->cpend ? s->cpend * 2 : 64; s->pend = realloc(s->pend, s->cpend * sizeof *s->pend); }
	s->pend[s->npend].id = id; s->pend[s->npend].eno = eno; s->pend[s->npend].flags = flags; s->pend[s->npend].path = dupstr(path); s->pend[s->npend].ino = ino; s->pend[s->npend].docid = docid; s->npend++; if (!s->firstms) s->firstms = now_ms();
	if (s->historydone_sent) s->live++; else s->history++;
	if (id > s->queued_id) s->queued_id = id;	/* what a FlushSync may wait for: never an event that was dropped */
	if (s->live >= QUEUE_SLOTS / 2 && !s->blocked_ms) stream_flush(s);	/* a half full queue does not wait for the latency (Apple's delivery thread is woken) */
}
static void stream_free(stream_t *s) { int i; for (i = 0; i < s->npend; i++) free(s->pend[i].path); free(s->pend); for (i = 0; i < s->np; i++) free(s->paths[i]); for (i = 0; i < s->nx; i++) free(s->excl[i]); memset(s, 0, sizeof *s); }
static void stream_drop(stream_t *s) { if (s->priv) mach_port_mod_refs(mach_task_self_, s->priv, 1, -1); if (s->d2f) mach_port_deallocate(mach_task_self_, s->d2f); stream_free(s); }

/* ---------- who may see an event ----------
 * A client that is not root and lacks the entitlement com.apple.private.vfs.authorized-access gets only the paths it could see itself (fseventsd 0x10000b6ac: the delivery thread takes the
 * client's uid and groups, then lstat()s the path; a path that is gone needs a readable parent or a watched root owned by the client).  It also asks the sandbox (file-read-metadata,
 * sandbox_check_by_audit_token) about the same path.  darwinator has no per-thread uid, so the same questions are answered from the permission bits (there are no ACLs there either). */
static int entitled(u32 pid) {
	static char buf[65536]; const char *key = "<key>com.apple.private.vfs.authorized-access</key>"; unsigned long n = strlen(key), i;
	memset(buf, 0, sizeof buf);
	if (csops((int)pid, 7 /* CS_OPS_ENTITLEMENTS_BLOB */, buf, sizeof buf - 1)) return 0;
	for (i = 8; i + n < sizeof buf - 8; i++) if (!memcmp(buf + i, key, n)) { for (i += n; buf[i] == ' ' || buf[i] == '\n' || buf[i] == '\t'; i++) {} return !strncmp(buf + i, "<true/>", 7); }
	return 0;
}
static int may(stream_t *s, const u8 *st, u32 want) {	/* struct stat (INODE64): st_mode at 4, st_uid at 16, st_gid at 20 */
	u16 mode; u32 uid, gid; int i; memcpy(&mode, st + 4, 2); memcpy(&uid, st + 16, 4); memcpy(&gid, st + 20, 4);
	if (uid == s->uid) return (mode >> 6 & want) == want;
	for (i = 0; i < s->ngroups; i++) if ((u32)s->groups[i] == gid) return (mode >> 3 & want) == want;
	return (mode & want) == want;
}
static int searchable(stream_t *s, const char *path) {	/* every directory above the object can be searched by the client: 1 yes, 0 no, -1 one of them is gone */
	char d[1100]; u8 st[144]; unsigned long i; strlcpy(d, path, sizeof d);
	for (i = 1; d[i]; i++) if (d[i] == '/') { d[i] = 0; if (stat_(d, st)) return -1; if (!may(s, st, 1)) return 0; d[i] = '/'; }
	return 1;
}
/* the name under which the file system has a path of the data volume: with the prefix as on a Mac, or without it where darwinator's volume has only the firmlinked name (/tmp, /root) */
static const char *on_disk(const char *p) {
	u8 st[144]; char d[1100]; unsigned long i;
	if (strncmp(p, "/System/Volumes/Data/", 21)) return p;
	strlcpy(d, p, sizeof d); for (i = 21; d[i] && d[i] != '/'; i++) {} d[i] = 0;
	return stat_(d + 20, st) ? p : p + 20;
}
/* a watched path is kept with its symbolic links resolved, as the kernel names the files: a stream on a link to a directory hears of the files under the
 * directory, under their real names (seen on macOS 26.7.2: a stream on a link reports the directory's paths).  What does not exist yet keeps its name
 * below the part that does.  A path of the data volume is resolved as the root has it (there a tmpfs covers the directory) and keeps the client's prefix. */
static char *watched(const char *p) {
	char d[1100], r[1100], o[2300]; long pre = strncmp(p, "/System/Volumes/Data/", 21) ? 0 : 20; const char *q = p + pre; unsigned long n, len = strlen(q);
	if (len == 0 || len >= sizeof d || q[0] != '/') return dupstr(p);
	strlcpy(d, q, sizeof d);
	for (n = len; n > 1; ) {
		d[n] = 0;
		if (realpath_(d, r)) break;
		while (n > 1 && d[--n] != '/') {}
	}
	if (n <= 1) return dupstr(p);
	if (pre && strncmp(r, "/System/Volumes/Data/", 21)) { memcpy(o, p, pre); strlcpy(o + pre, r, sizeof o - pre); } else strlcpy(o, r, sizeof o);
	strlcpy(o + strlen(o), q + n, sizeof o - strlen(o));
	return dupstr(o);
}
static int allowed(stream_t *s, const char *path) {	/* SANDBOX_FILTER_PATH | NOFOLLOW | NO_REPORT, as 0x10000ef38 */
	return !sandbox_check_by_audit_token(s->token, "file-read-metadata", 1 | SANDBOX_CHECK_NOFOLLOW | SANDBOX_CHECK_NO_REPORT, path);
}
static int visible(stream_t *s, const char *path, const char *root) {
	path = on_disk(path); root = on_disk(root);
	u8 st[144]; char d[1100]; int r = searchable(s, path);
	if (!r) return 0;
	if (r > 0 && !lstat_(path, st)) return allowed(s, path);
	strlcpy(d, path, sizeof d); char *sl = strrchr(d, '/'); if (sl && sl != d) { *sl = 0; if (searchable(s, d) > 0 && !stat_(d, st) && may(s, st, 4)) return allowed(s, d); }
	return !stat_(root, st) && *(u32 *)(st + 16) == s->uid && allowed(s, root);
}

/* does the event (path, flags) concern stream s, and what does the stream get */
static void deliver_entry(stream_t *s, ent_t *e, int history) {
	int i; u32 fl = e->flags; char tmp[1100], root[1100]; const char *p = e->path, *mnt = "";
	if (s->dev) { vol_t *v = vol_for(s->dev, 1); if (!v || v->dev != e->dev) return; tmp[0] = '/'; strlcpy(tmp + 1, volrel(v, e->path), sizeof tmp - 1); p = tmp; mnt = v->mnt[1] ? v->mnt : ""; }
	for (i = 0; i < s->np; i++) if (under(p, s->paths[i])) break;
	if (i == s->np) return;
	snprintf(root, sizeof root, "%s%s", mnt, s->paths[i]);
	for (i = 0; i < s->nx; i++) if (under(p, s->excl[i])) return;
	if (!history) { if ((s->flags & CF_IGNORESELF) && e->pid == s->pid) return; }
	if ((s->flags & CF_MARKSELF) && e->pid == s->pid) fl |= W_OWN;
	int check = s->filter && !(e->flags & (W_MOUNT | W_UNMOUNT));
	if (!(s->flags & CF_FILEEVENTS)) {	/* directory level: the containing directory, trailing slash, and only the flags Apple keeps for it (mask 0x7e23f800, fseventsd 0x100004e17) */
		char d[1100]; strlcpy(d, p, sizeof d); char *sl = strrchr(d, '/'); if (!sl) return; sl[1] = 0;
		if (check) { char full[1100]; snprintf(full, sizeof full, "%s%s", mnt, d); unsigned long l = strlen(full); if (l > 1) full[l - 1] = 0; if (!visible(s, full, root)) return; }
		stream_queue(s, e->id, fl & 0x7e23f800u, d, 0, 0, 0); return; }
	if (check && !visible(s, e->path, root)) return;
	stream_queue(s, e->id, fl, p, history ? 0 : e->eno, e->ino, e->docid);
}

static void ring_put(ent_t *e) { ent_t *r = &ring[ringhead % RING]; if (r->path) free(r->path); *r = *e; r->path = dupstr(e->path); ringhead++; }
static int held(u32 idx, u64 eno) {	/* some consumer still has the entry: the disk logger (not paged yet) or a client that has not been sent it */
	int i, j; if (idx >= pagedhead) return 1;
	for (i = 0; i < MAXSTREAM; i++) if (streams[i].used) for (j = 0; j < streams[i].npend; j++) if (streams[i].pend[j].eno == eno) return 1;
	return 0;
}
static int ignores_self(u32 pid) { int i; for (i = 0; i < MAXSTREAM; i++) if (streams[i].used && streams[i].pid == pid && (streams[i].flags & (CF_IGNORESELF | CF_MARKSELF))) return 1; return 0; }
static ent_t *ring_find(const char *path, u64 ino, u32 pid, u32 *idx) {	/* the newest entry this event belongs to, if it is still held */
	u32 i, n = ringhead < RING ? ringhead : RING; int self = ignores_self(pid); if (n > 8192) n = 8192;
	for (i = 1; i <= n; i++) { ent_t *r = &ring[(ringhead - i) % RING];
		if (!r->path || r->ino != ino || strcmp(r->path, path)) continue;
		if (self ? r->pid != pid : ignores_self(r->pid)) continue;
		*idx = ringhead - i; return held(*idx, r->eno) ? r : NULL; }
	return NULL;
}
static u32 dev_for_path(const char *p) {	/* the kernel leaves dev out for an object that is gone (the last link of a deleted file): the volume whose mount point is the longest prefix of the path */
	int i, best = -1; unsigned long bl = 0;
	for (i = 0; i < nvols; i++) { unsigned long m = strlen(vols[i].mnt); if (m > bl && !strncmp(p, vols[i].mnt, m) && (p[m] == '/' || !p[m])) { bl = m; best = i; } }
	if (best < 0) for (i = 0; i < nvols; i++) if (!strcmp(vols[i].mnt, "/System/Volumes/Data")) best = i;
	return best >= 0 ? vols[best].dev : 0;
}
static void log_event(u32 dev, u32 pid, const char *path, u32 flags, u64 ino, u32 docid) {
	if (!dev) { rescan_mounts(); dev = dev_for_path(path); }
	char full[1400]; vol_t *dv = vol_for(dev, 1);
	/* the data volume of pearOS is firmlinked into / as on the Mac: the Mac's kernel names its files /System/Volumes/Data/..., the client strips the prefix again (FSEvents.framework caller_path) */
	if (dv && !strcmp(dv->mnt, "/System/Volumes/Data") && strncmp(path, "/System/Volumes/Data/", 21)) { snprintf(full, sizeof full, "/System/Volumes/Data%s%s", path[0] == '/' ? "" : "/", path); path = full; }
	if (dv) {	/* never logged nor delivered (fseventsd 0x100004e17); the daemon's own log writes would otherwise feed it for ever */
		const char *rp = volrel(dv, path);
		if (!strncmp(rp, ".Spotlight-V100", 15) || !strncmp(rp, ".fseventsd", 10) || !strncmp(rp, ".MobileBackups", 14) || !strncmp(rp, "Backups.backupdb", 16)) return;
		unsigned long k; for (k = 0; rp[k]; k++) if (!strncmp(rp + k, "/.ubd/", 6)) return;
	}
	ent_t e; int i; u32 idx = 0; ent_t *r = ring_find(path, ino, pid, &idx);
	if (logon) { out("event "); out(path); lg(" type-flags 0x%lx at ms %ld", flags, now_ms() % 100000); }
	if (r && r->dev == dev && idx >= pagedhead) { r->flags |= flags; r->id = nextid++; r->pid = pid; e = *r; }
	else { memset(&e, 0, sizeof e); e.id = nextid++; e.flags = flags; e.path = (char *)path; e.dev = dev; e.pid = pid; e.ino = ino; e.docid = docid; e.eno = nexteno++;
		if (r && r->dev == dev) { e.flags |= r->flags; e.eno = r->eno; }	/* the logger has written it, a client still holds it */
		ring_put(&e); e = ring[(ringhead - 1) % RING]; }
	vol_for(dev, 1);
	for (i = 0; i < MAXSTREAM; i++) if (streams[i].used && streams[i].historydone_sent) deliver_entry(&streams[i], &e, 0);
}

/* ---------- kernel records -> events ---------- */
typedef struct { char path[1100]; u32 dev; u64 ino; i32 mode; u32 uid, docid; int have; } grp_t;
static u32 flags_for(int type, int second, i32 mode) {
	u32 f = 0;
	switch (type) { case FSE_CREATE_FILE: f = W_CREATED; break; case FSE_CREATE_DIR: f = W_CREATED_DIR; break; case FSE_DELETE: f = W_REMOVED; break; case FSE_STAT_CHANGED: f = W_INODEMETA; break;
	case FSE_RENAME: case FSE_EXCHANGE: f = W_RENAMED; break; case FSE_CONTENT_MODIFIED: f = W_MODIFIED; break; case FSE_FINDER_INFO_CHANGED: f = W_FINDERINFO; break; case FSE_CHOWN: f = W_CHOWN; break;
	case FSE_XATTR_MODIFIED: f = W_XATTR; break; case FSE_XATTR_REMOVED: f = W_XATTR_REMOVED; break; case FSE_CLONE: f = second ? W_CREATED | W_CLONED : 0; break; case FSE_DOCID_CREATED: case FSE_DOCID_CHANGED: f = W_INODEMETA; break; }
	switch (mode & 0170000) { case 0100000: f |= W_FILE; break; case 040000: f |= W_DIR; break; case 0120000: f |= W_SYMLINK; break; }
	if (mode & (i32)0x80000000) f |= W_HLINK; if (mode & 0x40000000) f |= W_LASTHLINK; if (mode & 0x08000000) f |= W_CLONED;
	return f;
}
static u8 *kbuf; static u64 klen, kcap;
static void handle_record(int type, u32 pid, grp_t *g, int ng) {
	int i; if (type == FSE_ACTIVITY || type == FSE_UNMOUNT_PENDING) return;
	if (type == FSE_EVENTS_DROPPED) {	/* the kernel's queue overflowed: every stream has to look again at what it watches */
		u64 id = nextid++;
		for (i = 0; i < MAXSTREAM; i++) if (streams[i].used && streams[i].historydone_sent && streams[i].np) stream_queue(&streams[i], id, W_MUSTSCAN | W_KERNDROP, streams[i].paths[0], 0, 0, 0);
		return;
	}
	if ((type == FSE_RENAME || type == FSE_EXCHANGE || type == FSE_CLONE) && ng >= 2) { for (i = 0; i < 2; i++) if (g[i].path[0]) log_event(g[i].dev ? g[i].dev : g[0].dev, pid, g[i].path, flags_for(type, i, g[i].mode ? g[i].mode : g[0].mode), type == FSE_RENAME ? g[0].ino : g[i].ino, g[i].docid); return; }	/* after a rename the object at the new name is the source's inode: the next event of that name is the same entry */
	if (ng >= 1 && !g[0].dev && !g[0].ino) return;	/* a path without facts (the last link of a deleted file) never reaches a client: the Mac's h2 stays 0x110100 after rm */
	if (ng >= 1 && g[0].path[0]) log_event(g[0].dev, pid, g[0].path, flags_for(type, 0, g[0].mode), g[0].ino, g[0].docid);
}
static void parse_kernel(void) {	/* int32 type, int32 pid, args (u16 type, u16 len, data)..., u16 FSE_ARG_DONE */
	u64 pos = 0;
	while (klen - pos >= 10) {
		u8 *p = kbuf + pos, *end = kbuf + klen; i32 type; u32 pid; grp_t g[2]; int ng = 0, done = 0; memset(g, 0, sizeof g);
		memcpy(&type, p, 4); memcpy(&pid, p + 4, 4); p += 8; type &= 0xfff;
		while (p + 2 <= end) {
			u16 at, len; memcpy(&at, p, 2); if (at == ARG_DONE) { p += 2; done = 1; break; } if (p + 4 > end) break; memcpy(&len, p + 2, 2); if (p + 4 + len > end) break; u8 *d = p + 4; grp_t *c = ng ? &g[ng - 1] : &g[0];
			if (at == ARG_STRING || at == ARG_PATH) { if (ng == 2) ng = 2; else ng++; c = &g[ng - 1]; unsigned long l = len; if (l >= sizeof c->path) l = sizeof c->path - 1; memcpy(c->path, d, l); c->path[l] = 0; c->have = 1; }
			else if (at == ARG_DEV && len == 4) memcpy(&c->dev, d, 4); else if (at == ARG_INO && len == 8) memcpy(&c->ino, d, 8); else if (at == ARG_MODE && len == 4) memcpy(&c->mode, d, 4);
			else if (at == ARG_UID && len == 4) memcpy(&c->uid, d, 4); else if (at == ARG_GID && len == 4) memcpy(&c->docid, d, 4);
			else if (at == ARG_FINFO && len >= 24) { memcpy(&c->ino, d, 8); memcpy(&c->dev, d + 8, 4); memcpy(&c->mode, d + 12, 4); memcpy(&c->uid, d + 16, 4); memcpy(&c->docid, d + 20, 4); }
			p += 4 + len;
		}
		if (!done) break;
		lock(); handle_record(type, pid, g, ng); unlock(); pos = p - kbuf;
	}
	if (pos) { memmove(kbuf, kbuf + pos, klen - pos); klen -= pos; }
}

/* ---------- finalising entries into the volume pages, and the history on disk ---------- */
static u64 startid;
static void sweep(int all) {	/* the disk logger: everything it holds goes to the volume pages every LOGGER_MS */
	static u64 last; u64 now = now_ms(); int i;
	if (ringhead - pagedhead > RING) pagedhead = ringhead - RING;
	if (!all && now - last < LOGGER_MS && ringhead - pagedhead <= LOGGER_HALF) return;
	last = now;
	while (pagedhead < ringhead) { ent_t *r = &ring[pagedhead % RING]; vol_t *v = vol_for(r->dev, 0); if (v && !v->ignored) { page_add(v, r); if (v->plen > 0x3e000) page_flush(v); } pagedhead++; }
	for (i = 0; i < nvols; i++) if (vols[i].plen > 12) page_flush(&vols[i]);
}
static int hexname(const char *n, u64 *v) { int i; u64 x = 0; for (i = 0; i < 16; i++) { char c = n[i]; if (c >= '0' && c <= '9') x = x * 16 + (c - '0'); else if (c >= 'a' && c <= 'f') x = x * 16 + c - 'a' + 10; else return 0; } if (n[16]) return 0; *v = x; return 1; }
static u8 *readfile(const char *p, u64 *n) { u8 st[144]; int fd = open(p, 0, 0); u8 *b; long r; u64 sz, got = 0; if (fd < 0) return NULL; if (stat_(p, st)) { close(fd); return NULL; } memcpy(&sz, st + 96, 8); b = malloc(sz + 1); while (b && got < sz && (r = read(fd, b + got, sz - got)) > 0) got += r; close(fd); *n = got; return b; }
typedef void (*rec_cb)(void *ctx, u64 id, u32 flags, u64 ino, u32 docid, const char *path);
/* a page's magic says its records: "1SLD" path, id, flags; "2SLD" also the inode; "3SLD" also the document id; written by a big-endian machine the magic and every number are reversed
 * (fseventsd 0x10000eac2, 0x10001331a).  Pages of old releases carry a checksum without the shift (0x10000d730). */
static u32 pagecrc_old(const u8 *b, u32 n) { u32 u = 0, i; for (i = 0; i < n; i++) u ^= crctab[(u8)(b[i] ^ (u >> 24))]; return u + (u == 0); }
static u64 num(const u8 *p, int n, int big) { u64 v = 0; int i; for (i = 0; i < n; i++) v |= (u64)p[big ? n - 1 - i : i] << (8 * i); return v; }
static unsigned long strnlen(const char *p, unsigned long max) { unsigned long i = 0; while (i < max && p[i]) i++; return i; }
static void each_record(const char *file, rec_cb cb, void *ctx) {	/* every record of a log file, crc checked */
	u64 n, un, o = 0; u8 *g = readfile(file, &n), *d; if (!g) return; d = gunzip(g, n, &un); free(g); if (!d) return;
	while (o + 12 <= un) { u8 *pg = d + o; int big, ver; u32 len, crc, rec;
		if (!memcmp(pg + 1, "SLD", 3) && pg[0] >= '1' && pg[0] <= '3') big = 0, ver = pg[0] - '0'; else if (!memcmp(pg, "DLS", 3) && pg[3] >= '1' && pg[3] <= '3') big = 1, ver = pg[3] - '0'; else break;
		crc = num(pg + 4, 4, big); len = num(pg + 8, 4, big); if (len < 12 || o + len > un) break;
		memset(pg + 4, 0, 4); o += len; if (crc != pagecrc(pg, len) && crc != pagecrc_old(pg, len)) continue;
		rec = ver == 1 ? 12 : ver == 2 ? 20 : 24;
		u8 *p = pg + 12, *e = pg + len; while (p < e) { char *path = (char *)p; u64 pl = strnlen(path, e - p); if (p + pl + 1 + rec > e) break;
			if (!strcmp(path, ".fseventsd/sl-compat")) break;	/* Apple reads no further in this page (fseventsd 0x10000ef38) */
			u8 *q = p + pl + 1; cb(ctx, num(q, 8, big), num(q + 8, 4, big), ver > 1 ? num(q + 12, 8, big) : 0, ver > 2 ? num(q + 20, 4, big) : 0, path); p = q + rec; } }
	free(d);
}
typedef struct { stream_t *s; vol_t *v; u64 since, below; u64 maxid; } rep_t;
static void rep_cb(void *c, u64 id, u32 fl, u64 ino, u32 doc, const char *path) {
	rep_t *r = c; if (id <= r->since || id >= r->below) return; char full[1300]; snprintf(full, sizeof full, "%s%s%s", r->v->mnt, r->v->mnt[1] ? "/" : "", path);
	ent_t e; memset(&e, 0, sizeof e); e.id = id; e.flags = fl; e.ino = ino; e.docid = doc; e.path = full; e.dev = r->v->dev; deliver_entry(r->s, &e, 1); if (id > r->maxid) r->maxid = id;
}
static int cmp_pend(const void *a, const void *b) { return strcmp(((const pend_t *)a)->path, ((const pend_t *)b)->path); }	/* Apple's replay: one event per path, sorted by path (observed on 26.7.2) */
static void replay(stream_t *s) {
	int i, k; rep_t r; u64 below = startid, last = 0; u32 n = ringhead < RING ? ringhead : RING;
	if (n && ring[(ringhead - n) % RING].id < below) below = ring[(ringhead - n) % RING].id;
	for (i = 0; i < nvols; i++) { vol_t *v = &vols[i]; vol_open(v); if (v->ignored) continue; void *d = opendir(v->dir); if (!d) continue; u8 *de; r.s = s; r.v = v; r.since = s->since; r.below = below; r.maxid = 0;
		while ((de = readdir_(d))) { u64 nm; if (hexname((char *)de + 21, &nm) && nm > s->since) { char f[1400]; snprintf(f, sizeof f, "%s/%s", v->dir, (char *)de + 21); each_record(f, rep_cb, &r); } } closedir(d); if (r.maxid > last) last = r.maxid; }
	for (k = 0; k < (int)n; k++) { ent_t *e = &ring[(ringhead - n + k) % RING]; if (e->path && e->id > s->since) { deliver_entry(s, e, 1); if (e->id > last) last = e->id; } }
	if (s->npend > 1) qsort(s->pend, s->npend, sizeof *s->pend, cmp_pend);
	stream_queue(s, last ? last : lastid(), W_HISTORYDONE, s->dev ? "/" : s->paths[0], 0, 0, 0);
	s->historydone_sent = 1;
}

/* ---------- pruning of old history ----------
 * Apple's daily activity (fseventsd 0x1000106a6) deletes a volume's logs only when the volume is very low on space (HFSIOC_GET_VERY_LOW_DISK, 786432 blocks on the APFS data volume of the
 * Mac VM), at most once in 7 days (the time of fseventsd-config); the volume then gets a new UUID and fseventsd-config keeps the old one and the last pruned id in extended attributes. */
static void prune(u64 cooldown) {
	int i;
	for (i = 0; i < nvols; i++) {
		vol_t *v = &vols[i]; u8 st[144], fs[2168]; char cfg[1300], num[24], old[37]; u32 low = 0, bsize; u64 blocks, avail; int fd;
		if (vol_open(v) || v->ignored || v->nolog) continue;
		snprintf(cfg, sizeof cfg, "%s/fseventsd-config", v->dir);
		if (!stat_(cfg, st) && now_s() - *(u64 *)(st + 48) < cooldown) continue;	/* st_mtime */
		if (statfs_(v->mnt, fs)) continue;
		bsize = *(u32 *)fs; blocks = *(u64 *)(fs + 8); avail = *(u64 *)(fs + 24);
		if (fsctl(v->mnt, 0x4004681bUL, &low, 0) || !low) { u64 b = (3UL << 30) / (bsize ? bsize : 4096); low = (u32)(b < blocks / 20 ? b : blocks / 20); }	/* the kernel has no such request: the Mac's 3 GB, on a small volume 5 % of it */
		if (getenv("FSEVENTSD_VERY_LOW_BLOCKS")) low = (u32)strtoul(getenv("FSEVENTSD_VERY_LOW_BLOCKS"), NULL, 10);
		if (low <= avail) continue;
		page_flush(v); unlink_logs(v->dir); v->curfile[0] = 0; strlcpy(old, v->uuid, sizeof old); uuid_write(v);
		fd = open(cfg, 0x601, 0600); if (fd >= 0) close(fd);
		snprintf(num, sizeof num, "%lu", (unsigned long)lastid());
		setxattr(cfg, "fsevents.previous_uuid", old, strlen(old), 0, 0x40); setxattr(cfg, "fsevents.last_pruned_event_id", num, strlen(num), 0, 0x40); set_acl(cfg);
		lg("pruned the history of a volume with %ld free blocks (limit %ld)", avail, low);
	}
}

/* ---------- a volume about to be unmounted ----------
 * Apple registers a DiskArbitration unmount approval (fseventsd 0x1000121e0), writes the volume's log out and lets go of the volume; it approves.  Same here, with DiskArbitration loaded at run time. */
static void sweep(int all);
static int (*da_path)(const void *, u8, u8 *, long); static void *(*da_desc)(void *), *(*da_value)(const void *, const void *); static void (*da_release)(const void *); static const void *da_key;
static void *unmount_approval(void *disk, void *ctx) {
	char path[1100]; void *d = da_desc(disk); const void *url; (void)ctx;
	if (!d) return NULL;
	url = da_value(d, da_key);
	if (url && da_path(url, 1, (u8 *)path, sizeof path)) { int i; lock(); sweep(1); for (i = 0; i < nvols; i++) if (!strcmp(vols[i].mnt, path)) vol_close(&vols[i]); unlock(); if (logon) { out("unmount pending "); out(path); out("\n"); } }
	da_release(d);
	return NULL;
}
static void *disks_watch(void *a) {
	void *cf = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", 1), *da = dlopen("/System/Library/Frameworks/DiskArbitration.framework/DiskArbitration", 1); (void)a;
	if (!cf || !da) { lg("no DiskArbitration: unmounts are not announced", 0, 0); return NULL; }
	void *(*create)(const void *) = dlsym(da, "DASessionCreate"); void (*reg)(void *, const void *, void *, void *) = dlsym(da, "DARegisterDiskUnmountApprovalCallback");
	void (*sched)(void *, void *, const void *) = dlsym(da, "DASessionScheduleWithRunLoop"); void *(*loop)(void) = dlsym(cf, "CFRunLoopGetCurrent"); void (*run)(void) = dlsym(cf, "CFRunLoopRun");
	const void **key = dlsym(da, "kDADiskDescriptionVolumePathKey"), **mode = dlsym(cf, "kCFRunLoopDefaultMode");
	da_desc = dlsym(da, "DADiskCopyDescription"); da_value = dlsym(cf, "CFDictionaryGetValue"); da_path = dlsym(cf, "CFURLGetFileSystemRepresentation"); da_release = dlsym(cf, "CFRelease");
	if (!create || !reg || !sched || !loop || !run || !key || !mode || !da_desc || !da_value || !da_path || !da_release) return NULL;
	void *s = create(NULL); if (!s) return NULL;
	da_key = *key; reg(s, NULL, (void *)unmount_approval, NULL); sched(s, loop(), *mode); run();
	return NULL;
}

/* ---------- volumes that appear and go ----------
 * Observed on macOS 26.7.2 (hdiutil attach / detach with a stream on /Volumes and on /): after the folder events of the mount point, one event with the path of the volume and
 * kFSEventStreamEventFlagMount; at the unmount the same with kFSEventStreamEventFlagUnmount.  The source here is the kernel's file system event filter (EVFILT_FS, as in
 * coreservicesd) and the difference of two mount tables.  These two events are not written to the history. */
#define EVFILT_FS_ (-9)
struct kev { u64 ident; short filter; u16 flags; u32 fflags; long data; void *udata; };
extern int kqueue(void);
extern int kevent(int, const struct kev *, int, struct kev *, int, const void *);
#define MAXMNT 64
typedef struct { u32 dev; char mnt[1024]; } mnt_t;
static mnt_t mounted[MAXMNT]; static int nmounted;
static int mount_table(mnt_t *t) {
	static u8 buf[2168 * MAXMNT]; int n = getfsstat_(buf, sizeof buf, 2), i, k = 0;
	for (i = 0; i < n && k < MAXMNT; i++) { u8 *e = buf + (u64)i * 2168; const char *fs = (const char *)(e + 72); if (!strcmp(fs, "devfs") || !strcmp(fs, "autofs") || !strcmp(fs, "fdescfs")) continue; t[k].dev = *(u32 *)(e + 48); strlcpy(t[k].mnt, (const char *)(e + 88), sizeof t[k].mnt); k++; }
	return k;
}
static void volume_event(const mnt_t *m, u32 flag) {
	ent_t e; int i; char full[1100]; const char *p = m->mnt;
	for (i = 0; i < nmounted; i++) if (!strcmp(mounted[i].mnt, "/System/Volumes/Data")) break;	/* the streams see the paths of the data volume with its prefix, as the kernel names them (log_event) */
	if (i < nmounted && strncmp(p, "/System/Volumes/", 16)) { snprintf(full, sizeof full, "/System/Volumes/Data%s", p); p = full; }
	memset(&e, 0, sizeof e); e.id = nextid++; e.flags = flag; e.path = (char *)p; e.eno = nexteno++;
	if (logon) { out(flag == W_MOUNT ? "mounted " : "unmounted "); out(m->mnt); out("\n"); }
	for (i = 0; i < MAXSTREAM; i++) { stream_t *s = &streams[i]; if (s->used && s->historydone_sent && !s->dev) deliver_entry(s, &e, 0); }
}
static void mounts_changed(void) {
	static mnt_t now[MAXMNT]; int n = mount_table(now), i, j;
	for (i = 0; i < nmounted; i++) {
		for (j = 0; j < n; j++) if (!strcmp(mounted[i].mnt, now[j].mnt)) break;
		if (j == n) { volume_event(&mounted[i], W_UNMOUNT); for (j = 0; j < nvols; j++) if (!strcmp(vols[j].mnt, mounted[i].mnt)) { free(vols[j].page); memmove(&vols[j], &vols[j + 1], (u64)(nvols - j - 1) * sizeof vols[0]); nvols--; break; } }
	}
	for (i = 0; i < n; i++) {
		for (j = 0; j < nmounted; j++) if (!strcmp(mounted[j].mnt, now[i].mnt)) break;
		if (j == nmounted) { rescan_mounts(); vol_for(now[i].dev, 1); volume_event(&now[i], W_MOUNT); }
	}
	memcpy(mounted, now, (u64)n * sizeof now[0]); nmounted = n;
}
static void *mounts_watch(void *a) {
	struct kev ch = { 0, EVFILT_FS_, 0x1 | 0x20 /* EV_ADD | EV_CLEAR */, 0xffffffffu, 0, 0 }, ev; int kq = kqueue();
	(void)a;
	if (kq < 0 || kevent(kq, &ch, 1, 0, 0, 0) < 0) { out("fseventsd: no file system events: mounts are not reported\n"); return NULL; }
	{ struct kev sg = { 15, -6 /* EVFILT_SIGNAL */, 0x1, 0, 0, 0 }; if (!kevent(kq, &sg, 1, 0, 0, 0)) signal(15, (void *)1 /* SIG_IGN */); }	/* launchd stops the job: write the log first */
	lg("watching volumes (%ld)", (u64)nmounted, 0);
	for (;;) { if (kevent(kq, 0, 0, &ev, 1, 0) < 1) { usleep(100000); continue; } if (ev.filter == -6) { int i; lock(); sweep(1); for (i = 0; i < nvols; i++) vol_close(&vols[i]); exit(0); } lg("file system event 0x%lx", ev.fflags, 0); lock(); mounts_changed(); lg("%ld volumes", (u64)nmounted, 0); unlock(); }
	return NULL;
}

/* ---------- the Mach side ---------- */
static u32 *reply_simple(u32 *r, u32 *q, u32 size, int kr) { u32 i; for (i = 0; i < size / 4 + 2; i++) r[i] = 0; r[0] = 0x12; r[1] = size; r[2] = q[2]; r[5] = q[5] + 100; r[7] = 1; r[8] = (u32)kr; return r; }
static stream_t *by_priv(u32 p) { int i; for (i = 0; i < MAXSTREAM; i++) if (streams[i].used && streams[i].priv == p) return &streams[i]; return NULL; }
static int do_register(u32 *q, const u32 *token, u32 uid, u32 pid, u32 *rep) {
	u64 a1, a2, a3, a4; u32 s1, s2, s3, s4, d2f, dev, np, totlen, nx, xlen, flags; u64 latbits, since; u8 *m = (u8 *)q; int i, slot = -1, kr = 0x10000003; double lat;
	if ((i32)q[0] >= 0 || q[6] != 5 || q[1] != 0xa0) return kr;
	memcpy(&a1, m + 40, 8); s1 = q[13]; memcpy(&a2, m + 56, 8); s2 = q[17]; memcpy(&a3, m + 72, 8); s3 = q[21]; memcpy(&a4, m + 88, 8); s4 = q[25];
	d2f = q[7]; memcpy(&dev, m + 112, 4); memcpy(&np, m + 116, 4); memcpy(&totlen, m + 124, 4); memcpy(&nx, m + 128, 4); memcpy(&xlen, m + 136, 4); memcpy(&latbits, m + 140, 8); memcpy(&flags, m + 148, 4); memcpy(&since, m + 152, 8);
	/* descriptor sizes are at +52 (idx 13), +68 (17), +84 (21), +100 (25): the MIG layout of the request */
	if (np == 0 || np > 0x1000 || s1 != np * 4 || totlen != s2 || s2 > 0x400000 || s4 > 0x400000 || s3 != nx * 4 || nx > 0x1000) goto fail;
	for (i = 0; i < MAXSTREAM; i++) if (!streams[i].used) { slot = i; break; }
	if (slot < 0) goto fail;
	{ stream_t *s = &streams[slot]; u32 *o1 = (u32 *)a1, *o3 = (u32 *)a3; const char *b2 = (const char *)a2, *b4 = (const char *)a4; u32 priv = 0, prev = 0;
	  memset(s, 0, sizeof *s);
	  for (i = 0; i < (int)np && i < 64; i++) { if (o1[i] >= s2) goto bad; s->paths[s->np++] = watched(b2 + o1[i]); }
	  for (i = 0; i < (int)nx && i < 64; i++) { if (o3[i] >= s4) goto bad; s->excl[s->nx++] = dupstr(b4 + o3[i]); }
	  if (mach_port_allocate(mach_task_self_, 1, &priv)) goto bad;
	  mach_port_insert_member(mach_task_self_, priv, pset); mach_port_request_notification(mach_task_self_, priv, 70, 1, priv, 0x15, &prev); if (prev) mach_port_deallocate(mach_task_self_, prev);
	  lat = (double)latbits / 1e6; s->used = 1; s->d2f = d2f; s->priv = priv; s->pid = pid; s->uid = uid; s->dev = dev; s->flags = flags; s->since = since; s->latency = lat; memcpy(&s->token, token, sizeof s->token);
	  s->filter = uid != 0 && !entitled(pid);
	  if (s->filter) { u8 *pw = getpwuid(uid); s->ngroups = 64; if (!pw || getgrouplist(*(char **)pw, *(int *)(pw + 20), s->groups, &s->ngroups) < 0) s->ngroups = 0; }
	  if (since == ~0UL) s->historydone_sent = 1; else replay(s);
	  for (i = 0; i < 16; i++) rep[i] = 0; rep[0] = 0x80000012; rep[1] = 0x28; rep[2] = q[2]; rep[5] = 66100; rep[6] = 1; rep[7] = priv; rep[9] = 0x00140000;
	  if (a1) vm_deallocate(mach_task_self_, a1, s1); if (a2) vm_deallocate(mach_task_self_, a2, s2); if (a3) vm_deallocate(mach_task_self_, a3, s3); if (a4) vm_deallocate(mach_task_self_, a4, s4);
	  lg("registered stream %ld at ms %ld", slot, now_ms() % 100000); lg("  since 0x%lx flags 0x%lx", since, flags); lg("  latency %ld us dev %ld", latbits, dev); if (logon) { out("  path0 "); out(s->paths[0]); out("\n"); } return 0;
bad:	  stream_free(s); }
fail:	if (a1) vm_deallocate(mach_task_self_, a1, s1); if (a2) vm_deallocate(mach_task_self_, a2, s2); if (a3) vm_deallocate(mach_task_self_, a3, s3); if (a4) vm_deallocate(mach_task_self_, a4, s4);
	if (d2f) mach_port_deallocate(mach_task_self_, d2f);
	return kr;
}
static void last_before(u32 dev, u64 t, u64 *res) {
	vol_t *v = vol_for(dev, 1); u64 names[256], best = 0; int n = 0, i; *res = 0; if (!v || v->ignored) return;
	void *d = opendir(v->dir); u8 *de; if (!d) return; while ((de = readdir_(d)) && n < 256) { u64 nm; if (hexname((char *)de + 21, &nm)) names[n++] = nm; } closedir(d);
	for (i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (names[j] < names[i]) { u64 x = names[i]; names[i] = names[j]; names[j] = x; }
	for (i = n - 1; i >= 0; i--) { char f[1400]; u8 st[144]; u64 ct, sz; snprintf(f, sizeof f, "%s/%016lx", v->dir, names[i]); if (lstat_(f, st)) continue; memcpy(&ct, st + 64, 8); memcpy(&sz, st + 96, 8); if (ct <= t && (i64)sz > 0) { best = names[i]; break; } }
	if (best) *res = best;	/* max id in the file + 1 = the file's name (fseventsd 0x10000946c returns the highest id it reads, plus one) */
}
static void purge_events(u32 dev, u64 upto) {
	vol_t *v = vol_for(dev, 1); void *d; u8 *de; if (!v || v->ignored) return; d = opendir(v->dir); if (!d) return;
	while ((de = readdir_(d))) { u64 nm; if (hexname((char *)de + 21, &nm) && (upto == ~0UL || nm < upto)) { char f[1400]; snprintf(f, sizeof f, "%s/%s", v->dir, (char *)de + 21); unlink(f); if (!strcmp(f, v->curfile)) v->curfile[0] = 0; } } closedir(d);
}
static void serve(void) {
	static u32 buf[4096]; u32 rep[32]; u32 *q = buf;
	for (;;) {
		u32 id, size, local, *tr, uid, pid;
		if (mach_msg(buf, 2 | 0x100000 | 0x03000000, 0, sizeof buf, pset, 0, 0) != 0) continue;
		id = buf[5]; size = buf[1]; local = buf[3]; tr = buf + ((size + 3) & ~3u) / 4; uid = tr[6]; pid = tr[10];
		lock();
		switch (id) {
		case 66000: { int kr = do_register(q, tr + 5, uid, pid, rep); if (kr) reply_simple(rep, q, 0x24, kr); else { unlock(); mach_msg(rep, 1, 0x28, 0, 0, 0, 0); continue; } break; }
		case 66001: { stream_t *s = by_priv(local); lg("flush rpc at ms %ld", now_ms() % 100000, 0); reply_simple(rep, q, 0x2c, 0); if (s) { u64 upto; stream_flush(s); upto = s->npend ? s->queued_id : s->lastdelivered; memcpy(&rep[9], &upto, 8); } else { u64 z = 0; memcpy(&rep[9], &z, 8); } break; }
		case 66002: { vol_t *v = vol_for(q[8], 1); const char *u = !v ? "NO-UUID-NO-DEV-INFO" : v->ignored ? "NO-UUID-VOLUME-IS-IGNORED" : v->uuid; reply_simple(rep, q, 0x48, 0); memset(&rep[9], 0, 36); memcpy(&rep[9], u, strlen(u) > 36 ? 36 : strlen(u)); break; }
		case 66003: { u64 c = lastid(); reply_simple(rep, q, 0x2c, 0); memcpy(&rep[9], &c, 8); break; }
		case 66004: { u64 t, r; memcpy(&t, &q[9], 8); last_before(q[8], t, &r); reply_simple(rep, q, 0x2c, 0); memcpy(&rep[9], &r, 8); break; }
		case 66005: { u64 up; memcpy(&up, &q[9], 8); if (tr[6] != 0) { reply_simple(rep, q, 0x28, 5); rep[9] = 13; rep[1] = 0x28; } else { purge_events(q[8], up); reply_simple(rep, q, 0x28, 0); rep[9] = 0; } break; }
		case 66006: { stream_t *s = by_priv(local); reply_simple(rep, q, 0x24, 0); if (s) { u32 p = s->priv; s->priv = 0; stream_drop(s); mach_port_mod_refs(mach_task_self_, p, 1, -1); } break; }
		case 70: { stream_t *s = by_priv(local); if (s) { u32 p = s->priv; s->priv = 0; stream_drop(s); mach_port_mod_refs(mach_task_self_, p, 1, -1); } unlock(); continue; }
		default: unlock(); if (buf[2]) { reply_simple(rep, q, 0x24, -303); mach_msg(rep, 1, 0x24, 0, 0, 0, 0); } else mach_msg_destroy(buf); continue;
		}
		unlock(); if (buf[2] == 0) continue; mach_msg(rep, 1, rep[1], 0, 0, 0, 0);
	}
}

/* ---------- the kernel side ---------- */
static int kfd = -1;
static void *ticker(void *a) {	/* batches that are due, finished log entries, pages */
	(void)a;
	for (;;) {
		u64 now; int i; usleep(25000); now = now_ms(); lock();
		for (i = 0; i < MAXSTREAM; i++) { stream_t *s = &streams[i]; if (!s->used || (!s->npend && !s->dropped)) continue; u64 lat = (u64)(s->latency * 1000.0); if (s->history || s->blocked_ms || s->dropped || ((s->flags & CF_NODEFER) ? (now - s->lastsend >= lat && now - s->firstms >= 100) || now - s->firstms >= lat : now - s->firstms >= lat)) stream_flush(s); }	/* NoDefer: the first event of a quiet period leaves after 100 ms, which lets a burst of one operation travel together (Apple's daemon lags about as much behind the kernel) */
		sweep(0);
		{ static u64 pruned; u64 every = getenv("FSEVENTSD_PRUNE_SECONDS") ? strtoul(getenv("FSEVENTSD_PRUNE_SECONDS"), NULL, 10) : PRUNE_S; if (!pruned) pruned = now; if (every && now - pruned >= every * 1000) { pruned = now; prune(every < PRUNE_S ? every : PRUNE_COOLDOWN_S); } }
		unlock();
	}
	return NULL;
}
static void *reader(void *a) {	/* a blocking read: the kernel device sleeps while its queue is empty and poll() on the clone is not relied on */
	static u8 tmp[65536]; (void)a;
	for (;;) {
		long n = read(kfd, tmp, sizeof tmp);
		if (n > 0) { if (klen + n > kcap) { kcap = (klen + n) * 2; kbuf = realloc(kbuf, kcap); } memcpy(kbuf + klen, tmp, n); klen += n; parse_kernel(); }
		else if (n < 0) usleep(100000);
		else usleep(20000);
	}
	return NULL;
}
int main(int argc, char **argv) {
	u32 port = 0, tid[2]; const char *feed = getenv("FSEVENTSD_FEED"); int kr, i;
	logon = getenv("FSEVENTSD_LOG") != NULL; (void)argc; (void)argv;
	crcinit(); startid = 2; nextid = 2;
	kr = bootstrap_check_in(bootstrap_port, "com.apple.FSEvents", &port);
	if (kr) { char t[80]; snprintf(t, sizeof t, "fseventsd: bootstrap_check_in(com.apple.FSEvents) failed 0x%x\n", kr); out(t); return 1; }
	mach_port_allocate(mach_task_self_, 3, &pset); mach_port_insert_member(mach_task_self_, port, pset);
	rescan_mounts();
	for (i = 0; i < nvols; i++) { vol_t *v = &vols[i]; vol_open(v); if (v->ignored) continue; void *d = opendir(v->dir); u8 *de; if (!d) continue; while ((de = readdir_(d))) { u64 nm; if (hexname((char *)de + 21, &nm) && nm > nextid) nextid = nm; } closedir(d); }
	startid = nextid;
	if (feed) kfd = open(feed, 2, 0);
	else { int dfd = open("/dev/fsevents", 0, 0); if (dfd < 0) { out("fseventsd: Could not access /dev/fsevents.\n"); return 1; } else { struct { i64 list; i32 num, depth; i64 fdp; } a; static signed char list[FSE_MAX_EVENTS]; int cfd = -1; for (i = 0; i < FSE_MAX_EVENTS; i++) list[i] = (i == FSE_ACTIVITY) ? 0 : 1; a.list = (i64)list; a.num = FSE_MAX_EVENTS; a.depth = 4096; a.fdp = (i64)&cfd; if (ioctl(dfd, FSEVENTS_CLONE, &a) < 0) { out("fseventsd: /dev/fsevents clone failed!\n"); return 1; } close(dfd); kfd = cfd; } }
	if (kfd < 0) { out("fseventsd: cannot open the event source\n"); return 1; }
	nmounted = mount_table(mounted);
	(void)tid; { u8 th[16], th2[16], th3[16], th4[16]; if (pthread_create(th, NULL, reader, NULL) || pthread_create(th2, NULL, ticker, NULL) || pthread_create(th3, NULL, mounts_watch, NULL) || pthread_create(th4, NULL, disks_watch, NULL)) return 1; }
	lg("serving com.apple.FSEvents, next event id %ld", nextid, 0);
	serve(); return 0;
}
