/* mds for pearOS: the Spotlight metadata server (job com.apple.metadata.mds), minimal.
 * Speaks the real wire of Apple's Metadata.framework (CoreServices): MIG subsystem 10030-10044 (check-in), 12000 (channel), 14000-14044 (configuration),
 * serialised plists in the "md03" byte format of _MDPlistBytes (MetadataUtilities).  All of it found by decompiling the client side and by running
 * Apple's own framework on the Mac VM: docs/development/MDS.md.  Plain C, raw Mach messages, no Apple code (same style as ../fseventsd).
 * Usage: mds        Environment: MDS_LOG=1 logs to stderr; MDS_VOLUMES=/a:/b serves those directories as volumes (tests; default = the mounted file systems). */
typedef unsigned int u32; typedef unsigned long u64; typedef unsigned char u8; typedef unsigned short u16; typedef int i32; typedef long i64;
#define NULL ((void *)0)
extern u32 bootstrap_port, mach_task_self_;
extern int bootstrap_check_in(u32, const char *, u32 *);
extern int mach_msg(void *, int, u32, u32, u32, u32, u32);
extern void mach_msg_destroy(void *);
extern int mach_port_allocate(u32, u32, u32 *);
extern int mach_port_insert_member(u32, u32, u32);
extern int vm_allocate(u32, u64 *, u64, int); extern int vm_deallocate(u32, u64, u64);
extern long read(int, void *, unsigned long); extern long write(int, const void *, unsigned long);
extern int gettimeofday(void *, void *); extern int open(const char *, int, ...); extern int close(int); extern int mkdir(const char *, int); extern int chown(const char *, unsigned, unsigned); extern int chmod(const char *, int); extern int rename(const char *, const char *);
extern int getuid_(void) __asm("_getuid");
extern int stat_(const char *, void *) __asm("_stat$INODE64");
extern int getfsstat_(void *, int, int) __asm("_getfsstat$INODE64");
extern void *malloc(unsigned long); extern void *calloc(unsigned long, unsigned long); extern void *realloc(void *, unsigned long); extern void free(void *);
extern void *memcpy(void *, const void *, unsigned long); extern void *memset(void *, int, unsigned long); extern int memcmp(const void *, const void *, unsigned long);
extern unsigned long strlen(const char *); extern int strcmp(const char *, const char *); extern int strncmp(const char *, const char *, unsigned long);
extern char *strchr(const char *, int); extern char *strstr(const char *, const char *); extern char *strrchr(const char *, int); extern unsigned long strlcpy(char *, const char *, unsigned long);
extern int snprintf(char *, unsigned long, const char *, ...);
extern char *getenv(const char *); extern u32 arc4random(void);

/* XPC: the client's first call is an XPC message {message = "GetClientPort"} to com.apple.metadata.mds (Metadata.framework, __MDAccessCopyClientPort): libxpc is Apple's/ours, not hand-rolled */
typedef void *xpc_object_t; typedef void (^xpc_handler_t)(xpc_object_t);
extern void *dispatch_source_create(const void *, unsigned long, unsigned long, void *); extern char _dispatch_source_type_mach_recv; extern void dispatch_source_set_event_handler(void *, void (^)(void)); extern void dispatch_resume(void *); extern void dispatch_main(void); extern void dispatch_async(void *, void (^)(void));
extern xpc_object_t xpc_connection_create_mach_service(const char *, void *, u64); extern void xpc_connection_set_event_handler(xpc_object_t, xpc_handler_t); extern void xpc_connection_resume(xpc_object_t);
extern void *xpc_get_type(xpc_object_t); extern const char *xpc_dictionary_get_string(xpc_object_t, const char *); extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t);
extern void xpc_dictionary_set_mach_send(xpc_object_t, const char *, u32); extern void xpc_connection_send_message(xpc_object_t, xpc_object_t); extern void xpc_release(xpc_object_t);
extern xpc_object_t xpc_connection_create_from_endpoint(xpc_object_t); extern xpc_object_t xpc_dictionary_get_value(xpc_object_t, const char *); extern xpc_object_t xpc_dictionary_create(const char *const *, const xpc_object_t *, unsigned long);
extern void xpc_dictionary_set_string(xpc_object_t, const char *, const char *); extern void xpc_dictionary_set_int64(xpc_object_t, const char *, i64); extern void xpc_dictionary_set_data(xpc_object_t, const char *, const void *, unsigned long);
extern char *xpc_copy_description(xpc_object_t); extern const void *xpc_dictionary_get_data(xpc_object_t, const char *, unsigned long *); extern char _xpc_type_connection, _xpc_type_dictionary;
extern int mach_port_insert_right(u32, u32, u32, u32);
extern int pthread_mutex_lock(void *); extern int pthread_mutex_unlock(void *);
static u8 ixmtx[64] = { 0xa7, 0xab, 0xaa, 0x32 };	/* PTHREAD_MUTEX_INITIALIZER of libpthread: signature 0x32AAABA7 */
static void ixlock(void) { pthread_mutex_lock(ixmtx); } static void ixunlock(void) { pthread_mutex_unlock(ixmtx); }
static int logon;
static char *strdup_(const char *s) { unsigned long n = strlen(s) + 1; char *p = malloc(n); if (p) memcpy(p, s, n); return p; }
static void out(const char *s) { write(2, s, strlen(s)); }
static void lg(const char *fmt, u64 a, u64 b) { char t[300]; if (!logon) return; snprintf(t, sizeof t, fmt, a, b); out("mds: "); out(t); out("\n"); }

/* ---------- request memory: the plist nodes and their strings live until the reply is sent (requests are served one after the other on one serial queue) ---------- */
typedef struct blk { struct blk *next; unsigned long used, size; u8 data[]; } blk_t;
static blk_t *ar_first, *ar_cur;
static void *ar_alloc(unsigned long n) {
	n = (n + 15) & ~15UL; if (!n) n = 16;
	while (!ar_cur || ar_cur->used + n > ar_cur->size) {
		if (ar_cur && ar_cur->next) { ar_cur = ar_cur->next; ar_cur->used = 0; continue; }
		unsigned long sz = n > 65536 ? n : 65536; blk_t *b = malloc(sizeof *b + sz); b->next = NULL; b->used = 0; b->size = sz; if (ar_cur) ar_cur->next = b; else ar_first = b; ar_cur = b;
	}
	void *p = ar_cur->data + ar_cur->used; ar_cur->used += n; memset(p, 0, n); return p;
}
typedef struct { blk_t *b; unsigned long used; } armark_t;
static armark_t ar_mark(void) { armark_t m = { ar_cur, ar_cur ? ar_cur->used : 0 }; return m; }
static void ar_release(armark_t m) { if (m.b) { ar_cur = m.b; ar_cur->used = m.used; } else { ar_cur = ar_first; if (ar_cur) ar_cur->used = 0; } }
static void ar_reset(void) { ar_cur = ar_first; if (ar_cur) ar_cur->used = 0; }
static char *adup(const char *s) { unsigned long n = strlen(s) + 1; char *p = ar_alloc(n); memcpy(p, s, n); return p; }
#define MD_ALLOC(n) ar_alloc(n)
#define MD_REALLOC(old, oldn, newn) memcpy(ar_alloc(newn), (old) ? (const void *)(old) : (const void *)"", (oldn))
#include "mdplist.h"

/* ---------- volumes and the store configuration (/.Spotlight-V100/VolumeConfiguration.plist, as Apple's) ---------- */
#define MAXVOL 16
#define DATAVOL "/System/Volumes/Data"
typedef struct { char mnt[1024]; char fs[16]; u32 dev; u8 vuuid[16], suuid[16]; char level[48]; int policy; } vol_t;
static vol_t vols[MAXVOL]; static int nvols;
static void uuid_new(u8 *u) { u32 i, r; for (i = 0; i < 4; i++) { r = arc4random(); memcpy(u + i * 4, &r, 4); } u[6] = (u[6] & 15) | 0x40; u[8] = (u[8] & 0x3f) | 0x80; }
static void uuid_str(const u8 *u, char *o) { snprintf(o, 37, "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X", u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7], u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]); }
static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static int uuid_parse(const char *s, u8 *u) { int i = 0, j = 0; while (s[i] && j < 16) { if (s[i] == '-') { i++; continue; } int a = hexv(s[i]), b = hexv(s[i + 1]); if (a < 0 || b < 0) return -1; u[j++] = a << 4 | b; i += 2; } return j == 16 ? 0 : -1; }
static const char *after(const char *hay, const char *key) { const char *p = hay; unsigned long n = strlen(key); for (; *p; p++) if (!strncmp(p, key, n)) return p + n; return NULL; }
static int read_file(const char *path, char *buf, unsigned long cap) { int fd = open(path, 0, 0); long n; if (fd < 0) return -1; n = read(fd, buf, cap - 1); close(fd); if (n < 0) return -1; buf[n] = 0; return (int)n; }
static const char *policy_name(int p) { return p >= 3 ? "kMDConfigSearchLevelReadWrite" : p == 2 ? "kMDConfigSearchLevelReadOnly" : p == 1 ? "kMDConfigSearchLevelFSSearchOnly" : "kMDConfigSearchLevelOff"; }
static int policy_num(const char *n) { return !strcmp(n, "kMDConfigSearchLevelReadWrite") ? 3 : !strcmp(n, "kMDConfigSearchLevelReadOnly") ? 2 : !strcmp(n, "kMDConfigSearchLevelFSSearchOnly") ? 1 : 0; }
static void config_path(vol_t *v, char *o, unsigned long n) { snprintf(o, n, "%s%s.Spotlight-V100/VolumeConfiguration.plist", v->mnt, !strcmp(v->mnt, "/") ? "" : "/"); }
static void config_write(vol_t *v) {
	char dir[1200], f[1300], t[1300], vu[37], su[37]; char b[3000]; int fd, n;
	snprintf(dir, sizeof dir, "%s%s.Spotlight-V100", v->mnt, !strcmp(v->mnt, "/") ? "" : "/"); mkdir(dir, 0710); chmod(dir, 0710); chown(dir, 0, 308);	/* modes and owner as the Mac's (ls -le: drwx--x--- root:_mds_stores, gid 308) */
	snprintf(f, sizeof f, "%s/Store-V2", dir); mkdir(f, 0710); chmod(f, 0710); chown(f, 0, 308); uuid_str(v->suuid, su); uuid_str(v->vuuid, vu); snprintf(f, sizeof f, "%s/Store-V2/%s", dir, su); mkdir(f, 0770); chmod(f, 0770); chown(f, 0, 308);
	n = snprintf(b, sizeof b, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\">\n<dict>\n"
		"\t<key>Annotations</key>\n\t<dict>\n\t\t<key>DefaultStore_EffectiveSearch</key>\n\t\t<integer>%d</integer>\n\t\t<key>DefaultStore_RequestedSearch</key>\n\t\t<integer>%d</integer>\n\t</dict>\n"
		"\t<key>ConfigurationVolumeUUID</key>\n\t<string>%s</string>\n\t<key>Exclusions</key>\n\t<array>\n\t</array>\n\t<key>Options</key>\n\t<dict>\n\t\t<key>ConfigurationType</key>\n\t\t<string>Default</string>\n\t</dict>\n"
		"\t<key>Stores</key>\n\t<dict>\n\t\t<key>%s</key>\n\t\t<dict>\n\t\t\t<key>IndexVersion</key>\n\t\t\t<integer>102</integer>\n\t\t\t<key>PartialPath</key>\n\t\t\t<string>%s</string>\n\t\t\t<key>PolicyLevel</key>\n\t\t\t<string>%s</string>\n\t\t</dict>\n\t</dict>\n</dict>\n</plist>\n",
		v->policy, v->policy, vu, su, v->mnt, v->level);
	snprintf(t, sizeof t, "%s/VolumeConfiguration.plist.new", dir); snprintf(f, sizeof f, "%s/VolumeConfiguration.plist", dir);
	fd = open(t, 0x601, 0600); if (fd < 0) { lg("cannot write the configuration of %s", (u64)v->mnt, 0); return; } write(fd, b, n); close(fd); chown(t, 0, 308); rename(t, f);
}
static void config_load(vol_t *v) {	/* ours or Apple's file: ConfigurationVolumeUUID, the first store UUID under Stores, its PolicyLevel */
	char f[1300]; static char b[16384]; const char *p, *q;
	uuid_new(v->vuuid); uuid_new(v->suuid); strlcpy(v->level, policy_name(3), sizeof v->level); v->policy = 3;
	config_path(v, f, sizeof f);
	if (read_file(f, b, sizeof b) > 0) {
		if ((p = after(b, "<key>ConfigurationVolumeUUID</key>")) && (p = after(p, "<string>"))) uuid_parse(p, v->vuuid);
		if ((p = after(b, "<key>Stores</key>")) && (q = after(p, "<key>")) && !uuid_parse(q, v->suuid)) { const char *l = after(q, "<key>PolicyLevel</key>"); if (l && (l = after(l, "<string>"))) { char nm[48]; int i = 0; while (l[i] && l[i] != '<' && i < 47) { nm[i] = l[i]; i++; } nm[i] = 0; strlcpy(v->level, nm, sizeof v->level); v->policy = policy_num(nm); } }
	} else config_write(v);
}
static void add_volume(const char *mnt, const char *fs) {
	u8 st[144]; vol_t *v; int i; if (nvols == MAXVOL) return; for (i = 0; i < nvols; i++) if (!strcmp(vols[i].mnt, mnt)) return;
	v = &vols[nvols]; memset(v, 0, sizeof *v); strlcpy(v->mnt, mnt, sizeof v->mnt); strlcpy(v->fs, fs, sizeof v->fs); if (!stat_(mnt, st)) v->dev = *(u32 *)st;
	config_load(v); nvols++;
}
static int datavol = -1, datashared;	/* the data volume store; shared = /System/Volumes/Data is the root mounted a second time (the image's nullfs), so its files are walked once, at / */
static int under(const char *p, const char *d) { unsigned long l = strlen(d); return !strncmp(p, d, l) && (p[l] == '/' || p[l] == 0); }
/* the stores of a running system, as the Mac has them: the root, the data volume, and the other disks; never the pseudo and memory file systems, the nullfs and union layers of the image, or what lives under /System/Volumes */
static int store_mount(const char *mnt, const char *fs) {
	static const char *const skip[] = { "devfs", "autofs", "fdescfs", "tmpfs", "procfs", "linprocfs", "linsysfs", "fusefs", "nullfs", "unionfs", "mqueuefs", NULL };
	static const char *const where[] = { "/System", "/tmp", "/var", "/private", "/dev", "/compat", "/usr", "/boot", NULL }; int i;
	for (i = 0; skip[i]; i++) if (!strcmp(fs, skip[i])) return 0; for (i = 0; where[i]; i++) if (under(mnt, where[i])) return 0; return 1;
}
static void scan_volumes(void) {
	const char *env = getenv("MDS_VOLUMES"); u8 a[144], b[144];
	if (env) { char one[1024]; while (*env) { const char *c = strchr(env, ':'); unsigned long n = c ? (unsigned long)(c - env) : strlen(env); if (n >= sizeof one) n = sizeof one - 1; memcpy(one, env, n); one[n] = 0; add_volume(one, "test"); env += n + (c ? 1 : 0); } return; }
	static u8 buf[2168 * 128]; int n = getfsstat_(buf, sizeof buf, 2), i, data = -1;
	add_volume("/", "root");
	for (i = 0; i < n; i++) if (!strcmp((const char *)(buf + (u64)i * 2168 + 88), DATAVOL)) data = i;
	if (data >= 0) { datavol = nvols; add_volume(DATAVOL, (const char *)(buf + (u64)data * 2168 + 72)); datashared = !stat_("/Library", a) && !stat_(DATAVOL "/Library", b) && !memcmp(a + 48, b + 48, 16) && !memcmp(a + 80, b + 80, 16);	/* the same folder by its times: darwinator presents the second mount as a volume of its own (apfs, other file ids) */
		{ char t[200]; snprintf(t, sizeof t, "mds: data volume: %s\n", datashared ? "the root mounted again, walked once" : "a volume of its own"); out(t); } }
	for (i = 0; i < n; i++) { u8 *e = buf + (u64)i * 2168; const char *mnt = (const char *)(e + 88), *fs = (const char *)(e + 72); if (strcmp(mnt, "/") && store_mount(mnt, fs)) add_volume(mnt, fs); }
}
static vol_t *vol_of(const char *path) {	/* the volume that holds an existing path: longest mount point prefix */
	u8 st[144]; vol_t *best = NULL; int i; unsigned long bl = 0; if (!path[0] || path[0] != '/') return NULL;
	if (stat_(path, st) && !strncmp(path, "/System/Volumes/Data/", 21)) path += 20;	/* the lab's path emulation reports the data volume as /System/Volumes/Data/...; the host path has no such prefix */
	if (stat_(path, st)) return NULL;
	for (i = 0; i < nvols; i++) { unsigned long l = strlen(vols[i].mnt); if (!strncmp(path, vols[i].mnt, l) && (path[l] == '/' || path[l] == 0 || l == 1) && l >= bl) { best = &vols[i]; bl = l; } }
	return best;
}

/* ---------- the answers ---------- */
static const char *const firmlinks[] = { "/Applications", "/Library", "/System/Library/Assets", "/System/Library/AssetsV2", "/System/Library/Caches", "/System/Library/CoreServices/CoreTypes.bundle/Contents/Library", "/System/Library/PreinstalledAssets", "/System/Library/PreinstalledAssetsV2", "/System/Library/Speech", "/Users", "/Volumes", "/cores", "/opt", "/pkg", "/private", "/usr/libexec/cups", "/usr/local", "/usr/share/snmp", NULL };	/* /usr/share/firmlinks of macOS 26.7.2, the order of the Mac's kMDSStoreFirmlinkMappings (sorted) */
static int is_firmlinked(const char *p) { int i; for (i = 0; firmlinks[i]; i++) { unsigned long l = strlen(firmlinks[i]); if (!strncmp(p, firmlinks[i], l) && (p[l] == '/' || p[l] == 0)) return 1; } return 0; }
static int is_datavol(const char *mnt) { return !strcmp(mnt, DATAVOL); }
static node *firmlink_dict(const vol_t *v) { node *d = n_dict(); int i; if (!is_datavol(v->mnt)) return d; for (i = 0; firmlinks[i]; i++) { char t[300]; snprintf(t, sizeof t, DATAVOL "%s", firmlinks[i]); put(d, firmlinks[i], n_str(adup(t))); } return d; }
/* a path of the data volume as users see it: through the firmlink when there is one (/System/Volumes/Data/Users/a -> /Users/a), as fsgetpath answers on the Mac */
static const char *user_path(const char *p) {
	int i; if (strncmp(p, DATAVOL "/", 20 + 1)) return p;
	for (i = 0; firmlinks[i]; i++) { unsigned long l = strlen(firmlinks[i]); if (!strncmp(p + 20, firmlinks[i], l) && (p[20 + l] == '/' || p[20 + l] == 0)) return p + 20; }
	return p;
}
static node *store_props(vol_t *v) {	/* what Apple's mds answers to mdsCopyStoreAttributes (the Mac's output, test/expected-apple.txt) */
	node *p = n_dict(), *a;
	put(p, "kMDSDiskStoreIsLowLatency", n_bool(1)); put(p, "kMDSDiskStorePolicy", n_int(3)); put(p, "kMDSDiskStoreSpindleNumber", n_int(1)); put(p, "kMDSStoreDevice", n_int(v->dev));
	put(p, "kMDSStoreFirmlinkMappings", firmlink_dict(v)); put(p, "kMDSStoreHasPersistentUUID", n_bool(1)); put(p, "kMDSStoreIsBackup", n_bool(0));
	a = n_arr(); add(a, n_str("kMDQueryScopeComputer")); add(a, n_str("kMDQueryScopeAllIndexed")); add(a, n_str("kMDQueryScopeComputerIndexed")); put(p, "kMDSStoreMetaScopes", a);
	a = n_arr(); add(a, n_str(v->mnt)); put(p, "kMDSStorePathScopes", a);
	put(p, "kMDSStoreSupportsTCC", n_bool(1)); put(p, "kMDSStoreSupportsVolFS", n_bool(1)); put(p, "kMDSStoreUUID", n_uuid(v->suuid)); put(p, "kMDSVolumeUUID", n_uuid(v->vuuid));
	return p;
}
static node *store_attributes(vol_t *v) {
	node *d = n_dict(); put(d, "kMDConfigCurrentSearchLevel", n_str(v->level)); put(d, "kMDConfigSearchLevel", n_str(v->level)); put(d, "kMDStoreProperties", store_props(v)); return d;
}
static node *store_paths(void) { node *a = n_arr(); int i; for (i = 0; i < nvols; i++) add(a, n_str(vols[i].mnt)); return a; }

/* ---------- Mach service ---------- */
static u32 svc, legacy, pset;	/* svc: receive right of the raw MIG port clients are sent (not a bootstrap name); legacy: com.apple.metadata.mds.legacy */
static void rep_error(u32 *r, u32 *q, int kr) { u32 i; for (i = 0; i < 10; i++) r[i] = 0; r[0] = 0x12; r[1] = 0x24; r[2] = q[2]; r[5] = q[5] + 100; r[7] = 1; r[8] = (u32)kr; }
static void rep_port(u32 *r, u32 *q) {	/* complex reply: one send right to our service port (what mdsClientCheckin / mdsManageCheckin return) */
	u32 i; for (i = 0; i < 12; i++) r[i] = 0; r[0] = 0x80000012; r[1] = 0x28; r[2] = q[2]; r[5] = q[5] + 100; r[6] = 1; r[7] = svc; r[9] = 0x14 << 16;	/* descriptor: MAKE_SEND (0x14) in bits 16-23, type 0 = port */
}
/* complex reply with one out-of-line byte array: header, desc count, OOL descriptor, NDR, byte count, return code (14009: size 0x3c with a return code; 14012: size 0x38 without one) */
static void rep_ool(u32 *r, u32 *q, u8 *data, u32 len, int kr, int withret) {
	u32 i; u64 a = (u64)data; for (i = 0; i < 16; i++) r[i] = 0; r[0] = 0x80000012; r[1] = withret ? 0x3c : 0x38; r[2] = q[2]; r[5] = q[5] + 100; r[6] = 1; memcpy(&r[7], &a, 8); r[9] = 0x01000101; r[10] = len; r[11] = 0; r[12] = 1; r[13] = len; r[14] = (u32)kr;
	/* r[7..8] descriptor address, r[9] flags (deallocate, virtual copy, OOL), r[10] size; NDR record at r[11..12]; r[13] byte count; r[14] return code */
}
static u8 *ool_copy(node *n, u32 *len) {	/* the blob must live in its own pages: the kernel moves it to the client */
	u32 bl; u8 *b = plist_bytes(n, &bl); u64 a = 0; vm_allocate(mach_task_self_, &a, bl, 1); memcpy((void *)a, b, bl); free(b); *len = bl; return (u8 *)a;
}
static node *dget(node *d, const char *k); static void ix_build(void);

static void serve_msgs(u32 port);
static void serve_msgs_(u32 port) {	/* every message that is queued on the port now (called by the dispatch source of the port; no thread sits in mach_msg) */
	static u32 buf[4096]; u32 rep[32]; u32 *q = buf;
	for (;;) {
		u32 id; if (mach_msg(buf, 2 | 0x100 | 0x100000 | 0x03000000, 0, sizeof buf, port, 0, 0) != 0) return;
		id = buf[5]; if (logon) { char t[200]; snprintf(t, sizeof t, "mds: request id %u size %u bits %x local %u (svc %u legacy %u)\n", id, buf[1], buf[0], buf[3], svc, legacy); out(t); if (id > 0x10000000) { u32 i; for (i = 0; i < buf[1] / 4 && i < 40; i++) { snprintf(t, sizeof t, "%08x ", buf[i]); out(t); } out("\n"); } }
		switch (id) {
		case 10031: case 10032: rep_port(rep, q); if (id == 10031 && buf[6] == 1) { u64 a; memcpy(&a, &buf[7], 8); if (a && buf[10]) vm_deallocate(mach_task_self_, a, buf[10]); } break;	/* the client's languages (plist bytes) are not used */
		case 14000: rep_error(rep, q, 0); break;	/* mdsPingServer */
		case 14009: { u32 n = buf[9]; char path[1100]; vol_t *v; if (n > 1024) { rep_error(rep, q, 22); break; } memcpy(path, &buf[10], n); path[n ? n - 1 : 0] = 0; v = vol_of(path);
			if (!v) { rep_error(rep, q, 2); break; }
			{ u32 l; const char *pp = path; unsigned long pl = strlen(pp); u8 *o; node *r;
			  if (!strncmp(pp, "/System/Volumes/Data/", 21) && strncmp(v->mnt, "/System/Volumes/Data", 20)) pp += 20, pl -= 20;	/* the lab's firmlink emulation */
			  while (pl > 1 && pp[pl - 1] == '/') pl--;
			  if (strlen(v->mnt) != pl || strncmp(v->mnt, pp, pl)) { r = n_dict(); put(r, "kMDConfigFailure", n_str("Store not marked as root")); }	/* what the Mac answers for a path inside a store (test/expected-apple.txt) */
			  else r = store_attributes(v);
			  o = ool_copy(r, &l); rep_ool(rep, q, o, l, 0, 1); } break; }
		case 14010: {	/* mdsSetStoreAttributes(path, plist bytes): what mdutil -i on|off and -E send; the plist is a dict of kMDConfig* keys */
			u64 a; u32 dsz = buf[10], n = buf[14]; char path[1100]; vol_t *v; node *d; u32 used;
			memcpy(&a, &buf[7], 8); if (n > 1024 || !a) { rep_error(rep, q, 22); break; } memcpy(path, &buf[15], n); path[n ? n - 1 : 0] = 0; v = vol_of(path); d = dsz ? plist_decode((u8 *)a, dsz, &used) : NULL;
			if (logon && d) { int k; for (k = 0; k + 1 < d->nkid; k += 2) { char t[300]; snprintf(t, sizeof t, "mds: 14010 %s = %s\n", d->kid[k]->s ? d->kid[k]->s : "?", d->kid[k + 1]->type == N_STR ? d->kid[k + 1]->s : d->kid[k + 1]->type == N_BOOL ? (d->kid[k + 1]->num ? "true" : "false") : "(other)"); out(t); } }
			if (a) vm_deallocate(mach_task_self_, a, dsz);
			if (!v || !d) { rep_error(rep, q, v ? 22 : 2); break; }
			ixlock(); { node *lv = dget(d, "kMDConfigSearchLevel"), *er = dget(d, "kMDConfigErase");
				if (lv && lv->s) { strlcpy(v->level, lv->s, sizeof v->level); v->policy = policy_num(lv->s); }
				if (er && er->num) { uuid_new(v->suuid); if (v->policy >= 2) ix_build(); }
				config_write(v); }
			ixunlock(); { u32 i; for (i = 0; i < 10; i++) rep[i] = 0; rep[0] = 0x12; rep[1] = 0x28; rep[2] = q[2]; rep[5] = q[5] + 100; rep[7] = 1; rep[8] = 0; rep[9] = 0; } break; }	/* success of a routine with one out value: size 0x28, return code 0, the value */
		case 14012: { u32 l; u8 *o = ool_copy(store_paths(), &l); rep_ool(rep, q, o, l, 0, 0); break; }
		default: rep_error(rep, q, -303); break;	/* MIG_BAD_ID */
		}
		if (buf[2] == 0) continue;
		{ int kr = mach_msg(rep, 1, rep[1], 0, 0, 0, 0); if (kr) { lg("reply failed 0x%lx", (u64)kr, 0); mach_msg_destroy(rep); } }
	}
}
static void serve_msgs(u32 port) { serve_msgs_(port); ar_reset(); }
/* openQuery: the client sent {message, streamConnection (an endpoint), params (md03 plist: kMDQueryString, kMDScopeArray, kMDAttributeArray, ...)}; the server connects to the endpoint and sends
 * {message = "queryResults", status, oidVector (xpc data: u64 oids), valueArray (md03 array: one array of attribute values per oid)} (Metadata.framework _MDQueryHandleConnection). */
/* ---------- the file name index (the first slice of Spotlight's store: name and basic attributes of every file of the volumes; live updates come with fseventsd) ---------- */
typedef struct { u64 oid; char *path; const char *name; u32 vol; u32 mode; u32 dev; i64 size; i64 mtime; i64 mtime_ns, btime, btime_ns, ctime; u32 uid, gid; i64 blocks; int hnext, onext, uc, kc, impdone; u8 *imp; u32 implen; } ent_t;	/* path NULL: a removed entry; hnext/onext: the hash chains (index + 1); uc/kc: the cached content type */
static ent_t *ix; static u32 nix, cix, ndead;
#define HSIZE (1u << 18)
static int hpath[HSIZE], hoid[HSIZE];
static u32 hstr(const char *p) { u32 h = 2166136261u; while (*p) h = (h ^ (u8)*p++) * 16777619u; return h & (HSIZE - 1); }
static u32 hnum(u64 v) { return (u32)((v * 0x9e3779b97f4a7c15UL) >> 46) & (HSIZE - 1); }
static void ix_link(u32 i) { u32 h = hstr(ix[i].path), o = hnum(ix[i].oid); ix[i].hnext = hpath[h]; hpath[h] = (int)i + 1; ix[i].onext = hoid[o]; hoid[o] = (int)i + 1; }
static ent_t *ix_by_path(const char *p) { int i; for (i = hpath[hstr(p)]; i; i = ix[i - 1].hnext) if (ix[i - 1].path && !strcmp(ix[i - 1].path, p)) return &ix[i - 1]; return NULL; }
static void ix_clear(void) { u32 i; for (i = 0; i < nix; i++) { free(ix[i].path); free(ix[i].imp); } nix = ndead = 0; memset(hpath, 0, sizeof hpath); memset(hoid, 0, sizeof hoid); }
static void ix_kill(ent_t *e) { free(e->path); free(e->imp); e->path = NULL; e->imp = NULL; ndead++; }
static void ix_compact(void) {	/* drop the removed entries once they are many: the chains are built again */
	u32 i, o = 0; if (ndead < 1024 || ndead < nix / 4) return; for (i = 0; i < nix; i++) if (ix[i].path) ix[o++] = ix[i]; nix = o; ndead = 0; memset(hpath, 0, sizeof hpath); memset(hoid, 0, sizeof hoid); for (i = 0; i < nix; i++) ix_link(i);
}
static u32 store_token(int i) { return 0x6b000000u | (u32)(i + 1) << 21; }	/* the Mac's tokens: 0x6b000000 | index << 21 (0x6b200000 for /, 0x6b400000 for the data volume); the same token with bit 20 set (0x6b500000) names the file-system-only store of that volume (captured with FetchItems on macOS 26.7.2) */
#define FS_TOKEN 0x100000u
/* what the Mac's mds never puts into the index (measured with mdfind on macOS 26.7.2, docs/development/MDS.md 3.6): hidden entries (a name that starts with a dot), everything inside a package (an .app, .bundle ...: the package is one item), the temporary and log folders, the Preferences and Logs folders of a Library.  Such items are still answered by FetchItems, from the file-system-only store. */
static int in_package(const char *p); static int pkg_dir(const char *p);
static int never_index(const char *p) {
	const char *nm = strrchr(p, '/'), *q; unsigned long l; if (p[0] == '/' && !p[1]) return 0; nm = nm ? nm + 1 : p; if (nm[0] == '.') return 1;
	if (!strncmp(p, "/System/Volumes/Data/", 21)) p += 20;
	if (!strcmp(p, "/tmp") || !strcmp(p, "/private/tmp") || !strcmp(p, "/var/log") || !strcmp(p, "/private/var/log")) return 1;
	if (!strcmp(nm, "Preferences") || !strcmp(nm, "Logs")) { l = (unsigned long)(nm - p); if (l >= 9 && !strncmp(p + l - 9, "/Library/", 9)) return 1; q = p + l - 1; (void)q; }
	return 0;
}
static void ix_set(ent_t *e, const u8 *st) {
	if (e->impdone && (e->mtime != *(i64 *)(st + 48) || e->mtime_ns != *(i64 *)(st + 56) || e->size != *(i64 *)(st + 96))) { free(e->imp); e->imp = NULL; e->impdone = 0; }	/* the contents changed: import again */
	e->oid = *(u64 *)(st + 8); e->mode = *(u16 *)(st + 4); e->dev = *(u32 *)st; e->size = *(i64 *)(st + 96); e->mtime = *(i64 *)(st + 48); e->mtime_ns = *(i64 *)(st + 56); e->btime = *(i64 *)(st + 80); e->btime_ns = *(i64 *)(st + 88); e->ctime = *(i64 *)(st + 64); e->uid = *(u32 *)(st + 16); e->gid = *(u32 *)(st + 20); e->blocks = *(i64 *)(st + 104); e->uc = e->kc = 0;
}
static void ix_add(u32 vol, const char *path, const u8 *st) {
	ent_t *e; if (datashared && is_firmlinked(path)) vol = (u32)datavol;
	if ((e = ix_by_path(path))) { if (e->oid == *(u64 *)(st + 8)) { ix_set(e, st); e->vol = vol; return; } ix_kill(e); }
	if (nix == cix) { cix = cix ? cix * 2 : 1024; ix = realloc(ix, cix * sizeof *ix); }
	e = &ix[nix]; memset(e, 0, sizeof *e); e->path = strdup_(path); e->name = strrchr(e->path, '/'); e->name = e->name ? e->name + 1 : e->path; if (!e->name[0]) e->name = e->path;
	e->vol = vol; ix_set(e, st); ix_link(nix++);
}
extern void *opendir(const char *); extern void *readdir_(void *) __asm("_readdir$INODE64"); extern int closedir(void *); extern int lstat_(const char *, void *) __asm("_lstat$INODE64");
static int other_volume(u32 vol, const char *p) { int i; for (i = 0; i < nvols; i++) if ((u32)i != vol && !strcmp(vols[i].mnt, p)) return 1; return !strcmp(p, "/dev") || !strcmp(p, "/proc") || !strcmp(p, "/System/Volumes"); }
/* the walk runs beside the queries: the lock is taken for each entry, so a query answers with what is in the index so far (as the Mac's Spotlight does while it indexes) */
static void ix_walk(u32 vol, const char *dir, int depth) {
	void *d = opendir(dir); u8 *de; if (!d || depth > 40) { if (d) closedir(d); return; }
	while ((de = readdir_(d))) {
		const char *nm = (const char *)de + 21; char p[2048]; u8 st[144]; int isd; if (!strcmp(nm, ".") || !strcmp(nm, "..") || !strcmp(nm, ".Spotlight-V100") || !strcmp(nm, ".fseventsd")) continue;
		snprintf(p, sizeof p, "%s%s%s", dir, !strcmp(dir, "/") ? "" : "/", nm); if (lstat_(p, st) || never_index(p)) continue; isd = (*(u16 *)(st + 4) & 0xf000) == 0x4000;
		ixlock(); ix_add(vol, p, st); isd = isd && !pkg_dir(p) && !other_volume(vol, p); ixunlock();
		if (isd) ix_walk(vol, p, depth + 1);
	}
	closedir(d);
}
static void *scanq; static void import_users(void);
static void ix_scan(void) {	/* the initial scan and the scan after lost events or `mdutil -E`: one at a time, on the scan queue */
	int i; u8 st[144]; ixlock(); ix_clear(); ixunlock();
	for (i = 0; i < nvols; i++) { if (i == datavol && datashared) continue; if (!stat_(vols[i].mnt, st)) { ixlock(); ix_add(i, vols[i].mnt, st); ixunlock(); } ix_walk(i, vols[i].mnt, 0); }
	lg("index: %ld entries", nix, 0); dispatch_async(scanq, ^{ import_users(); }); if (logon) { u32 k; for (k = 0; k < nix && k < 12; k++) { char t[1300]; ixlock(); if (ix[k].path) { snprintf(t, sizeof t, "mds:   %s size %ld mode %o oid %lx\n", ix[k].path, (u64)ix[k].size, ix[k].mode, ix[k].oid); out(t); } ixunlock(); } }
}
extern void *dispatch_queue_create(const char *, void *);
static void ix_build(void) { dispatch_async(scanq, ^{ ix_scan(); }); }


/* ---------- live updates: Apple's FSEvents client of CoreServices, served by our fseventsd (docs/development/FSEVENTSD.md) ---------- */
typedef void *CFTypeRef_; extern void *CFArrayCreate(void *, const void **, long, const void *); extern void *CFStringCreateWithCString(void *, const char *, u32); extern const char kCFTypeArrayCallBacks;
extern void *FSEventStreamCreate(void *, void (*)(void *, void *, unsigned long, void *, const u32 *, const u64 *), void *, void *, u64, double, u32);
extern void FSEventStreamSetDispatchQueue(void *, void *); extern int FSEventStreamStart(void *);
static void ix_remove_tree(const char *p) { u32 i; unsigned long l = strlen(p); for (i = 0; i < nix; i++) if (ix[i].path && !strncmp(ix[i].path, p, l) && (ix[i].path[l] == 0 || ix[i].path[l] == '/')) ix_kill(&ix[i]); }
static int vol_prefix(const char *p) { int i, best = -1; unsigned long bl = 0; if (datashared && is_firmlinked(p)) return datavol; for (i = 0; i < nvols; i++) { unsigned long l = strlen(vols[i].mnt); if (!strncmp(p, vols[i].mnt, l) && (p[l] == 0 || p[l] == '/' || l == 1) && l >= bl) { best = i; bl = l; } } return best; }
/* one path changed: look at the file system again.  A directory is only walked (and what was below it only searched for) when it is new, gone or replaced; returns the directory to walk */
static int ix_refresh(const char *p) {
	int v = vol_prefix(p); u8 st[144]; ent_t *e; int gone, isd, wasd; if (v < 0 || never_index(p) || in_package(p) || under(p, "/System/Volumes")) return -1;
	gone = lstat_(p, st) != 0; e = ix_by_path(p); wasd = e && (e->mode & 0xf000) == 0x4000; isd = !gone && (*(u16 *)(st + 4) & 0xf000) == 0x4000;
	if (gone) { if (e) { if (wasd) ix_remove_tree(p); else ix_kill(e); } return -1; }
	if (e && e->oid == *(u64 *)(st + 8) && wasd == isd) { ix_set(e, st); return -1; }
	if (wasd) ix_remove_tree(p); ix_add((u32)v, p, st); return isd && !pkg_dir(p) && !other_volume((u32)v, p) ? v : -1;
}
static u64 fs_events_seen;
static void fs_cb(void *s, void *info, unsigned long n, void *paths, const u32 *flags, const u64 *ids) {
	char **pp = paths; unsigned long i; (void)s; (void)info; (void)ids;
	ixlock();
	for (i = 0; i < n; i++) { const char *p = pp[i]; char t[1100]; unsigned long l = strlen(p); if (flags[i] & 1) { ix_build(); continue; }	/* must scan subdirs -> the events were dropped: scan everything again */
		if (l > 1 && p[l - 1] == '/') { memcpy(t, p, l - 1); t[l - 1] = 0; p = t; } if (!strncmp(p, "/System/Volumes/Data/", 21)) p += 20;
		if (strstr(p, "/.Spotlight-V100") || strstr(p, "/.fseventsd")) continue;
		{ int w = ix_refresh(p); fs_events_seen++; if (w >= 0) { char *d = strdup_(p); dispatch_async(scanq, ^{ ix_walk((u32)w, d, 0); free(d); }); } } }
	dispatch_async(scanq, ^{ import_users(); });
	ix_compact(); ixunlock(); lg("fsevents: %ld events, index now %ld entries", n, nix - ndead);
}
static void fs_start(void) {
	int i; void *arr, *strs[MAXVOL]; void *st;
	for (i = 0; i < nvols; i++) strs[i] = CFStringCreateWithCString(NULL, vols[i].mnt, 0x08000100);
	arr = CFArrayCreate(NULL, (const void **)strs, nvols, &kCFTypeArrayCallBacks);
	st = FSEventStreamCreate(NULL, fs_cb, NULL, arr, ~0UL, 0.1, 0x12);	/* since now, latency 0.1 s, kFSEventStreamCreateFlagFileEvents | NoDefer */
	if (!st) { out("mds: FSEventStreamCreate failed\n"); return; }
	FSEventStreamSetDispatchQueue(st, dispatch_queue_create("mds.fsevents", NULL)); if (!FSEventStreamStart(st)) out("mds: FSEventStreamStart failed (is fseventsd there?)\n"); else lg("watching %ld volumes through FSEvents", nvols, 0);
}

/* attribute values of an entry (a small, honest set: what the file system tells; kMDItemKind and kMDItemContentType from the extension) */
static int ci_eq(char a, char b) { if (a >= 'A' && a <= 'Z') a += 32; if (b >= 'A' && b <= 'Z') b += 32; return a == b; }
#include "uti_gen.h"
static int ut_find(const char *name) { int i; for (i = 0; i < UT_NTYPES; i++) if (!strcmp(ut_name[i], name)) return i; return -1; }
static int ent_isdir(const ent_t *e) { return (e->mode & 0xf000) == 0x4000; }
static int ext_lookup(const char *name, int *kind_idx) {	/* extension (case-insensitive) -> index of the preferred UTI, or -1 */
	const char *dot = strrchr(name, '.'); int i; if (!dot || dot == name || !dot[1]) return -1;
	for (i = 0; i < UT_NEXT; i++) { const char *a = dot + 1, *b = ut_ext[i].ext; while (*a && ci_eq(*a, *b)) { a++; b++; } if (!*a && !*b) { if (kind_idx) *kind_idx = i; return ut_ext[i].uti; } }
	return -1;
}
static int uti_compute(const ent_t *e, int *kind_idx);
static int uti_index(const ent_t *e, int *kind_idx) {	/* cached: every attribute of every item of a query asks for it */
	ent_t *w = (ent_t *)e; if (!w->uc) { int k; int u = uti_compute(e, &k); w->uc = u + 2; w->kc = k + 2; } if (kind_idx) *kind_idx = w->kc - 2; return w->uc - 2;
}
static int uti_compute(const ent_t *e, int *kind_idx) {
	int u; if (kind_idx) *kind_idx = -1;
	if ((e->mode & 0xf000) == 0xa000) return ut_find("public.symlink");
	u = ext_lookup(e->name, kind_idx);
	if (ent_isdir(e)) { int d = u >= 0 ? u : -1, k; /* a folder is a package only when its extension says so */ if (d >= 0) { int c = ut_find("public.directory"), seen = 0; for (k = ut_conf_off[d]; k < ut_conf_off[d + 1] && !seen; k++) { int p = ut_conf[k]; if (p == c || !strcmp(ut_name[p], "com.apple.package") || !strcmp(ut_name[p], "com.apple.bundle")) seen = 1; } if (seen) return d; } if (kind_idx) *kind_idx = -1; return ut_find("public.folder"); }
	if (u >= 0) return u;
	return ut_find((e->mode & 0100) ? "public.unix-executable" : "public.data");
}
static void ut_tree(int i, int *out, int *n, int max) {	/* DFS preorder over the conformances, each type once: the order of kMDItemContentTypeTree */
	int k; for (k = 0; k < *n; k++) if (out[k] == i) return; if (*n < max) out[(*n)++] = i;
	for (k = ut_conf_off[i]; k < ut_conf_off[i + 1]; k++) ut_tree(ut_conf[k], out, n, max);
}
static int pkg_name(const char *comp, unsigned long l) {	/* a path component whose extension is declared as a package type (.app, .bundle, .framework, .rtfd ...) */
	char t[256]; ent_t f; int ki, u, tr[40], n = 0, i; if (l >= sizeof t) return 0; memcpy(t, comp, l); t[l] = 0; memset(&f, 0, sizeof f); f.name = t; f.path = t; f.mode = 040755;
	u = uti_index(&f, &ki); if (u < 0 || ki < 0) return 0; ut_tree(u, tr, &n, 40); for (i = 0; i < n; i++) if (!strcmp(ut_name[tr[i]], "com.apple.package")) return 1; return 0;
}
static int pkg_dir(const char *p) { const char *nm = strrchr(p, '/'); nm = nm ? nm + 1 : p; return pkg_name(nm, strlen(nm)); }
static int in_package(const char *p) {	/* some ancestor is a package */
	const char *c = p, *s; while ((s = strchr(c + (*c == '/'), '/'))) { if (s > c + 1 && pkg_name(c + (*c == '/'), (unsigned long)(s - c - (*c == '/')))) return 1; c = s; } return 0;
}
static const char *kind_of(const ent_t *e) { int ki; int u = uti_index(e, &ki); if (ent_isdir(e) && ki < 0) return "Folder"; if (ki >= 0 && ut_ext[ki].kind[0]) return ut_ext[ki].kind; if (!strcmp(ut_name[u], "public.unix-executable")) return "Unix executable"; if ((e->mode & 0xf000) == 0xa000) return "Alias"; return "Document"; }
static int ext_hidden(const ent_t *e) { int ki; (void)uti_index(e, &ki); return ent_isdir(e) && ki >= 0 && !strcmp(ut_ext[ki].ext, "app"); }	/* the Finder hides the extension of applications (the Mac: kMDItemFSIsExtensionHidden = 1 for .app) */
static const char *display_name(const ent_t *e, char *buf, unsigned long n) { unsigned long l = strlen(e->name); strlcpy(buf, e->name, n); if (ext_hidden(e) && l > 4) buf[l - 4] = 0; return buf; }
extern void *opendir(const char *); extern void *readdir_(void *) __asm("_readdir$INODE64"); extern int closedir(void *);
static void tree_size(const char *dir, i64 *logical, i64 *phys, int depth);
static i64 node_count(const ent_t *e) { void *d = opendir(e->path); u8 *de; i64 n = 0; if (!d) return 0; while ((de = readdir_(d))) { const char *nm = (const char *)de + 21; if (strcmp(nm, ".") && strcmp(nm, "..")) n++; } closedir(d); return n; }
static void tree_size(const char *dir, i64 *logical, i64 *phys, int depth) {	/* the size of a package is the sum of what is inside (the Mac's kMDItemLogicalSize / PhysicalSize of an .app) */
	void *d = opendir(dir); u8 *de; if (!d || depth > 20) { if (d) closedir(d); return; }
	while ((de = readdir_(d))) { const char *nm = (const char *)de + 21; char p[2048]; u8 st[144]; if (!strcmp(nm, ".") || !strcmp(nm, "..")) continue; snprintf(p, sizeof p, "%s/%s", dir, nm); if (lstat_(p, st)) continue;
		if ((*(u16 *)(st + 4) & 0xf000) == 0x4000) tree_size(p, logical, phys, depth + 1); else { *logical += *(i64 *)(st + 96); *phys += *(i64 *)(st + 104) * 512; } }
	closedir(d);
}
static double cfdate(i64 s, i64 ns) { return (double)(s - 978307200) + (double)ns / 1e9; }
static double cfday(i64 s) { i64 d = (s - 978307200); d -= ((d % 86400) + 86400) % 86400; return (double)d; }	/* midnight UTC (the *_Ranking attributes) */
/* an extension the system does not know: the content type is a dynamic identifier "dyn.<base 32>", built bit for bit as the system builds it (SDK/src/UTI.m; checked on macOS 26.7.2: x.zzz -> dyn.ah62d4rv4ge81y8x4,
 * ü.ñññ -> dyn.ah62d4rv4ge86hqsd0hb5c).  Only ASCII letters change case.  The tree of such a file is [public.item, dyn.x, public.data] (captured with mdls). */
static int dyn_name(const ent_t *e, char *out, unsigned long cap) {
	static const char sym[] = "abcdefghkmnpqrstuvwxyz0123456789"; static const char head[] = "00000" "0011111100110000001111010011011000111010" "0011000100111101";	/* 0, conformance public.data, tag class public.filename-extension */
	char bits[2200]; unsigned long nb, i, k; const char *dot = strrchr(e->name, '.'), *x; int ki;
	if (ent_isdir(e) || (e->mode & 0xf000) == 0xa000 || !dot || dot == e->name || !dot[1] || ext_lookup(e->name, &ki) >= 0) return 0;
	strlcpy(bits, head, sizeof bits); nb = strlen(bits);
	for (x = dot + 1; *x && nb + 8 < sizeof bits; x++) { u8 c = (u8)*x; if (c >= 'A' && c <= 'Z') c += 32; for (k = 0; k < 8; k++) bits[nb++] = (c >> (7 - k)) & 1 ? '1' : '0'; }
	while (nb && bits[nb - 1] == '0') nb--; while (nb % 5) bits[nb++] = '0'; if (4 + nb / 5 + 1 > cap) return 0;
	memcpy(out, "dyn.", 4); for (i = 0; i < nb / 5; i++) { int v = 0; for (k = 0; k < 5; k++) v = v * 2 + (bits[i * 5 + k] == '1'); out[4 + i] = sym[v]; } out[4 + nb / 5] = 0; return 1;
}
static node *extra_value(const ent_t *e, const char *a); static node *fs_value(const ent_t *e, const char *a); static node *imp_value(const ent_t *e, const char *a);
/* the Mac reports file names decomposed (NFD: "u" + U+0308) in kMDItemFSName / DisplayName, whatever the file system returns (measured: a file created as NFC "ue.nnn" is NFD in mdls) */
extern void *CFStringCreateMutableCopy(void *, long, const void *); extern void CFStringNormalize(void *, long); extern unsigned char CFStringGetCString(const void *, char *, long, u32); extern void CFRelease(const void *);
static int name_ascii(const char *s) { for (; *s; s++) if ((unsigned char)*s >= 0x80) return 0; return 1; }
static const char *nfd_name(const char *s) {
	void *c, *m; char buf[2200]; if (name_ascii(s)) return adup(s);
	c = CFStringCreateWithCString(NULL, s, 0x08000100); if (!c) return adup(s); m = CFStringCreateMutableCopy(NULL, 0, c); CFRelease(c); if (!m) return adup(s);
	CFStringNormalize(m, 0); if (!CFStringGetCString(m, buf, sizeof buf, 0x08000100)) { CFRelease(m); return adup(s); } CFRelease(m); return adup(buf);
}
static node *attr_value(const ent_t *e, const char *attr) {	/* NULL = no such attribute for the item (stored as a null) */
	static char db[1100]; int ki, u = uti_index(e, &ki), isdir = ent_isdir(e); const char *a = attr;
	{ node *v = imp_value(e, a); if (v) return v; }
	if (!strcmp(a, "kMDItemPath")) return n_str(adup(user_path(e->path)));
	if (!strcmp(a, "kMDItemFSName")) return n_str(nfd_name(e->name));
	if (!strcmp(a, "kMDItemDisplayName")) return n_str(nfd_name(display_name(e, db, sizeof db)));
	if (!strcmp(a, "_kMDItemDisplayNameWithExtensions")) return n_str(nfd_name(e->name));
	if (!strcmp(a, "kMDItemAlternateNames")) { node *r; if (name_ascii(e->name) && !(isdir && ext_hidden(e))) return NULL; r = n_arr(); add(r, n_str(nfd_name(e->name))); return r; }
	if (!strcmp(a, "kMDItemFSSize") || !strcmp(a, "kMDItemLogicalSize") || !strcmp(a, "kMDItemPhysicalSize")) {	/* folders have none (the Mac does not match them: test/expected-queries-apple.txt); a package has the sum of its contents */
		i64 lo = e->size, ph = e->blocks * 512; if (isdir && !pkg_dir(e->path)) return NULL; if (isdir) { lo = ph = 0; tree_size(e->path, &lo, &ph, 0); }
		return n_int(!strcmp(a, "kMDItemPhysicalSize") ? ph : lo); }
	if (!strcmp(a, "kMDItemContentType")) { if (dyn_name(e, db, sizeof db)) return n_str(adup(db)); return n_str(ut_name[u]); }
	if (!strcmp(a, "kMDItemContentTypeTree")) { if (dyn_name(e, db, sizeof db)) { node *r = n_arr(); add(r, n_str("public.item")); add(r, n_str(adup(db))); add(r, n_str("public.data")); return r; } int t[40], n = 0, i; node *r = n_arr(); ut_tree(u, t, &n, 40); for (i = 0; i < n; i++) add(r, n_str(ut_name[t[i]])); return r; }
	if (!strcmp(a, "kMDItemKind")) return n_str(kind_of(e));
	if (!strcmp(a, "kMDItemFSContentChangeDate") || !strcmp(a, "kMDItemContentModificationDate")) return n_date(cfdate(e->mtime, e->mtime_ns));
	if (!strcmp(a, "kMDItemFSCreationDate") || !strcmp(a, "kMDItemContentCreationDate") || !strcmp(a, "kMDItemDateAdded")) return n_date(cfdate(e->btime, e->btime_ns));
	if (!strcmp(a, "kMDItemContentModificationDate_Ranking") || !strcmp(a, "kMDItemInterestingDate_Ranking")) return n_date(cfday(e->mtime));
	if (!strcmp(a, "kMDItemContentCreationDate_Ranking") || !strcmp(a, "kMDItemDateAdded_Ranking")) return n_date(cfday(e->btime));
	if (!strcmp(a, "kMDItemFSOwnerUserID")) return n_int(e->uid);
	if (!strcmp(a, "kMDItemFSOwnerGroupID")) return n_int(e->gid);
	if (!strcmp(a, "kMDItemFSInvisible")) return n_bool(e->name[0] == '.');
	if (!strcmp(a, "kMDItemFSIsExtensionHidden")) return n_bool(ext_hidden(e));
	if (!strcmp(a, "kMDItemFSLabel") || !strcmp(a, "kMDItemFSFinderFlags") || !strcmp(a, "kMDItemDocumentIdentifier")) return n_int(0);
	if (!strcmp(a, "kMDItemFSCreatorCode") || !strcmp(a, "kMDItemFSTypeCode")) return n_int(0);	/* the Mac stores 0 (mdls prints ""); the 4 bytes of a type code are not set on our files */
	if (!strcmp(a, "kMDItemFSNodeCount")) return isdir ? n_int(node_count(e)) : NULL;
	return extra_value(e, a);
}

/* ---------- queries: kMDQueryString (predicate: attr ==|!=|<|>|<=|>= value[cdw], &&, ||, !, parentheses; * and ? wildcards) ---------- */
typedef struct pred { int op; struct pred *l, *r; char attr[64]; char val[1024]; char mod[8]; i64 num; double dnum; int isnum; } pred_t;	/* op: 1 and, 2 or, 3 not, 4 compare */
typedef struct { const char *p; int err; } pp_t;
static void ws(pp_t *q) { while (*q->p == ' ' || *q->p == '\t') q->p++; }
static int wild(const char *p, const char *s, int ci) {
	if (!*p) return !*s; if (*p == '*') { while (*p == '*') p++; if (!*p) return 1; for (; *s; s++) if (wild(p, s, ci)) return 1; return wild(p, s, ci); }
	if (!*s) return 0; { const char *lit = *p == '\\' && p[1] ? p + 1 : NULL; const char *c = lit ? lit : p; if ((lit || *p != '?') && (ci ? !ci_eq(*c, *s) : *c != *s)) return 0; return wild(c + 1, s + 1, ci); }
}
/* the w modifier: the pattern may start at any word of the value (after a separator, or at a capital after a small letter) */
static int word_start(const char *s, const char *at) { u8 c = *at, b; if (at == s) return 1; b = at[-1]; if (b == ' ' || b == '_' || b == '-' || b == '.' || b == '(' || b == '[') return 1; return c >= 'A' && c <= 'Z' && b >= 'a' && b <= 'z'; }
static int wild_words(const char *p, const char *s, int ci) { const char *at; for (at = s; *at; at++) if (word_start(s, at) && wild(p, at, ci)) return 1; return wild(p, s, ci); }
static void fold(const char *in, char *out, unsigned long n) {	/* d modifier: Latin-1 letters lose their accents */
	static const char base[] = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"; unsigned long q = 0;
	while (*in && q + 2 < n) { u8 c = *in; if ((c == 0xcc && (u8)in[1] >= 0x80) || (c == 0xcd && (u8)in[1] >= 0x80 && (u8)in[1] <= 0xaf)) { in += 2; continue; } /* a combining mark of a decomposed name */ if (c == 0xc3 && (u8)in[1] >= 0x80 && (u8)in[1] <= 0xbf) { out[q++] = base[(u8)in[1] - 0x80]; in += 2; } else out[q++] = *in++; } out[q] = 0;
}
static pred_t *pp_or(pp_t *q);
static pred_t *pp_term(pp_t *q) {
	pred_t *n; ws(q);
	if (*q->p == '(') { q->p++; n = pp_or(q); ws(q); if (*q->p == ')') q->p++; else q->err = 1; return n; }
	if (*q->p == '!') { q->p++; n = calloc(1, sizeof *n); n->op = 3; n->l = pp_term(q); return n; }
	n = calloc(1, sizeof *n); n->op = 4; { int i = 0; while (*q->p && *q->p != ' ' && *q->p != '=' && *q->p != '!' && *q->p != '<' && *q->p != '>' && i < 63) n->attr[i++] = *q->p++; n->attr[i] = 0; }
	ws(q); { int opc = 0; if (q->p[0] == '=' && q->p[1] == '=') { opc = '='; q->p += 2; } else if (q->p[0] == '=') { opc = '='; q->p++; } else if (q->p[0] == '!' && q->p[1] == '=') { opc = '!'; q->p += 2; } else if (q->p[0] == '<' && q->p[1] == '=') { opc = 'l'; q->p += 2; } else if (q->p[0] == '>' && q->p[1] == '=') { opc = 'g'; q->p += 2; } else if (q->p[0] == '<') { opc = '<'; q->p++; } else if (q->p[0] == '>') { opc = '>'; q->p++; } else q->err = 1; n->mod[7] = (char)opc; }
	ws(q);
	if (*q->p == '"' || *q->p == '\'') { char qc = *q->p++; int i = 0; while (*q->p && *q->p != qc && i < 1023) { if (*q->p == '\\' && q->p[1] && i < 1022) n->val[i++] = *q->p++; n->val[i++] = *q->p++; } n->val[i] = 0; if (*q->p == qc) q->p++; else q->err = 1; { int m = 0; while ((*q->p == 'c' || *q->p == 'd' || *q->p == 'w' || *q->p == 't') && m < 6) n->mod[m++] = *q->p++; } }
	else if (!strncmp(q->p, "$time.", 6)) {	/* $time.now(seconds), $time.today(days): dates as CFAbsoluteTime */
		u64 tv[2]; i64 now, off = 0, sign = 1; int today; q->p += 6; today = !strncmp(q->p, "today", 5); if (!today && strncmp(q->p, "now", 3)) q->err = 1; q->p += today ? 5 : 3;
		if (*q->p == '(') { q->p++; if (*q->p == '-') { sign = -1; q->p++; } while (*q->p >= '0' && *q->p <= '9') off = off * 10 + (*q->p++ - '0'); if (*q->p == ')') q->p++; else q->err = 1; }
		gettimeofday(tv, NULL); now = (i64)tv[0] - 978307200; if (today) now -= now % 86400; n->dnum = (double)(now + sign * off * (today ? 86400 : 1)); n->num = (i64)n->dnum; n->isnum = 1; }
	else { int i = 0, neg = *q->p == '-'; i64 v = 0; if (neg) q->p++; while (*q->p >= '0' && *q->p <= '9') { v = v * 10 + (*q->p - '0'); q->p++; i++; } if (!i) q->err = 1; n->num = neg ? -v : v; n->dnum = (double)n->num; n->isnum = 1; }
	return n;
}
static pred_t *pp_and(pp_t *q) { pred_t *l = pp_term(q); for (;;) { ws(q); if (q->p[0] == '&' && q->p[1] == '&') { pred_t *n = calloc(1, sizeof *n); q->p += 2; n->op = 1; n->l = l; n->r = pp_term(q); l = n; } else return l; } }
static pred_t *pp_or(pp_t *q) { pred_t *l = pp_and(q); for (;;) { ws(q); if (q->p[0] == '|' && q->p[1] == '|') { pred_t *n = calloc(1, sizeof *n); q->p += 2; n->op = 2; n->l = l; n->r = pp_and(q); l = n; } else return l; } }
static int pred_eval(pred_t *p, const ent_t *e);
static int pred_cmp(pred_t *p, const ent_t *e) {
	if (p->op == 4 && (!strcmp(p->attr, "*") || !strcmp(p->attr, "**"))) {	/* any attribute: the names and what is in the file */
		static const char *const any[] = { "kMDItemFSName", "kMDItemDisplayName", "kMDItemTextContent", "kMDItemTitle", "kMDItemAuthors", "kMDItemKind", NULL }; pred_t c = *p; int i, r = 0;
		for (i = 0; any[i] && !r; i++) { strlcpy(c.attr, any[i], sizeof c.attr); r = pred_cmp(&c, e); } return r; }
	if (p->op == 1) return pred_eval(p->l, e) && pred_eval(p->r, e); if (p->op == 2) return pred_eval(p->l, e) || pred_eval(p->r, e); if (p->op == 3) return !pred_eval(p->l, e);
	{ node *v = attr_value(e, p->attr); int opc = p->mod[7], r, ci = strchr(p->mod, 'c') != NULL;
	  if (!v) return opc == '!';
	  if (v->type == N_ARR) { int k, any = 0; for (k = 0; k < v->nkid; k++) if (v->kid[k]->s && (strchr(p->mod, 'w') ? wild_words(p->val, v->kid[k]->s, ci) : wild(p->val, v->kid[k]->s, ci))) any = 1; return opc == '!' ? !any : any; }	/* an attribute with several values matches when one does */
	  if (v->type == N_INT || v->type == N_BOOL) { i64 x = v->num, y = p->num; if (!p->isnum) { const char *c = p->val; int neg = *c == '-'; if (neg) c++; y = 0; while (*c >= '0' && *c <= '9') y = y * 10 + (*c++ - '0'); if (neg) y = -y; }	/* mdfind quotes numbers: kMDItemFSSize=="2" */ r = opc == '=' ? x == y : opc == '!' ? x != y : opc == '<' ? x < y : opc == '>' ? x > y : opc == 'l' ? x <= y : x >= y; return r; }
	  if (v->type == N_DBL || v->type == N_DATE) { double x = v->dbl, y = p->isnum ? p->dnum : 0; if (!p->isnum) return 0; return opc == '=' ? x == y : opc == '!' ? x != y : opc == '<' ? x < y : opc == '>' ? x > y : opc == 'l' ? x <= y : x >= y; }
	  if (p->isnum || v->type != N_STR) return opc == '!';
	  { int m, only = 1; const char *c; const char *pat = p->val, *sv = v->s;
	    for (c = p->val; *c; c++) if (*c != '*') only = 0;
	    if (only) return opc == '!';	/* a pattern of wildcards only matches nothing (Apple's mds, test/expected-queries-apple.txt) */
	    if (strchr(p->mod, 'd')) { unsigned long la = strlen(p->val) + 4, lb = strlen(v->s) + 4; char *fa = ar_alloc(la), *fb = ar_alloc(lb); fold(p->val, fa, la); fold(v->s, fb, lb); pat = fa; sv = fb; }
	    m = strchr(p->mod, 'w') || !strcmp(p->attr, "kMDItemTextContent") ? wild_words(pat, sv, ci) : wild(pat, sv, ci);	/* the text of a file is searched by its words */ return opc == '!' ? !m : opc == '=' ? m : 0; } }
}
static int pred_eval(pred_t *p, const ent_t *e) { armark_t am = ar_mark(); int r = pred_cmp(p, e); ar_release(am); return r; }
static void pred_free(pred_t *p) { if (!p) return; pred_free(p->l); pred_free(p->r); free(p); }
static int path_under(const char *p, const char *s, unsigned long l) { return !strncmp(p, s, l) && (p[l] == '/' || p[l] == 0 || l == 1 || s[l - 1] == '/'); }
static int in_scope(const ent_t *e, node *scopes) {
	int i; if (!scopes || !scopes->nkid) return 1;
	for (i = 0; i < scopes->nkid; i++) { const char *s = scopes->kid[i]->s; unsigned long l; if (!s) continue; if (!strncmp(s, "kMDQueryScope", 13)) return 1; if (datavol >= 0 && !strcmp(s, DATAVOL)) { if ((int)e->vol == datavol) return 1; continue; }
		/* the lab's path emulation reports the data volume as /System/Volumes/Data/...; the host path is without that prefix */
		if (!strncmp(s, "/System/Volumes/Data/", 21)) s += 20; l = strlen(s); { const char *up = user_path(e->path); if (path_under(e->path, s, l) || path_under(up, s, l)) return 1; } }
	return 0;
}
static node *dget(node *d, const char *k) { int i; for (i = 0; i + 1 < d->nkid; i += 2) if (d->kid[i]->s && !strcmp(d->kid[i]->s, k)) return d->kid[i + 1]; return NULL; }

/* ---------- stream to the client ---------- */
static xpc_object_t stream_conn;
static void send_seqs(xpc_object_t c, const u64 *w, u32 nw, node **plists, u32 np) {	/* {message: queryResults, status, oidVector, valueArray (one md03 plist per sequence)} */
	u8 *all = NULL; u32 tot = 0, i, l; xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
	for (i = 0; i < np; i++) { u8 *b = plist_bytes(plists[i], &l); all = realloc(all, tot + l); memcpy(all + tot, b, l); tot += l; free(b); }
	xpc_dictionary_set_string(d, "message", "queryResults"); xpc_dictionary_set_int64(d, "status", 0); xpc_dictionary_set_data(d, "oidVector", w, nw * 8UL); xpc_dictionary_set_data(d, "valueArray", all, tot);
	xpc_connection_send_message(c, d); xpc_release(d); free(all);
}
static void open_query(xpc_object_t m) {
	unsigned long pl = 0; const void *pd = xpc_dictionary_get_data(m, "params", &pl); node *params, *qs, *sc, *at; pred_t *pr; pp_t q; u32 used, i, nattr;
	xpc_object_t ep = xpc_dictionary_get_value(m, "streamConnection"); xpc_object_t c; u64 *w; node **pls; u32 nw = 0, np = 0, v; u32 *cnt; u32 **sel;
	if (!ep || !pd) return; params = plist_decode(pd, pl, &used); if (!params) return;
	c = xpc_connection_create_from_endpoint(ep); if (!c) return; xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; }); xpc_connection_resume(c); stream_conn = c;
	qs = dget(params, "kMDQueryString"); sc = dget(params, "kMDScopeArray"); at = dget(params, "kMDAttributeArray"); nattr = at ? at->nkid : 0;
	q.p = qs && qs->s ? qs->s : ""; q.err = 0; pr = pp_or(&q); ws(&q); if (*q.p) q.err = 1;
	lg("query \"%ld\" (parse error %ld)", (u64)(qs ? 1 : 0), q.err); if (logon && qs && qs->s) { out("mds: kMDQueryString = "); out(qs->s); out("\n"); }
	ixlock(); cnt = calloc(nvols + 1, sizeof *cnt); sel = calloc(nvols + 1, sizeof *sel);
	for (i = 0; i < nix && !q.err; i++) if (ix[i].path && vols[ix[i].vol].policy >= 2 && in_scope(&ix[i], sc) && pred_eval(pr, &ix[i])) { v = ix[i].vol; sel[v] = realloc(sel[v], (cnt[v] + 1) * sizeof **sel); sel[v][cnt[v]++] = i; }
	w = malloc((nix + 3 * (nvols + 1)) * 8 + 64); pls = calloc(3 * (nvols + 1) + 2, sizeof *pls);
	/* what Apple's mds sends (captured at _MDQueryCallback on the Mac): per store a sequence 0xadd with the oids of the hits (plist [null, [null x attributes] per oid]: the values are fetched afterwards), then 0xe01 for the store, 0xe01 of store 0 for the query */
	for (v = 0; v < (u32)nvols; v++) if (cnt[v]) { u32 j, k; node *p = n_arr(); w[nw++] = (u64)store_token(v) << 32 | 0xaddUL << 16 | cnt[v]; add(p, n_null());
		for (j = 0; j < cnt[v]; j++) { node *r = n_arr(); w[nw++] = ix[sel[v][j]].oid; for (k = 0; k < (nattr ? nattr : 1); k++) add(r, n_null()); add(p, r); } pls[np++] = p; }
	for (v = 0; v < (u32)nvols; v++) if (cnt[v]) { node *p = n_arr(); w[nw++] = (u64)store_token(v) << 32 | 0xe01UL << 16; add(p, n_null()); pls[np++] = p; }
	{ node *p = n_arr(); w[nw++] = 0xe01UL << 16; add(p, n_null()); pls[np++] = p; }
	ixunlock(); send_seqs(c, w, nw, pls, np); lg("query done: %ld hits", 0, 0); { u64 tot = 0; for (v = 0; v < (u32)nvols; v++) tot += cnt[v]; lg("hits: %ld", tot, 0); }
	for (v = 0; v < (u32)nvols; v++) free(sel[v]); free(sel); free(cnt); free(w); free(pls); pred_free(pr);
}
/* {message: requestAllStoresProperties, timeout}: reply {status, plistBytes (one dict per store, appended), storeTokens (u64 per store)}; the dicts are what the Mac's mds answers (device, snapshots, volfs, uuid) */
static void stores_reply(xpc_object_t r) {
	int i; u8 *all = NULL; u32 tot = 0; u64 tok[MAXVOL];
	for (i = 0; i < nvols; i++) { static const u8 snap[24] = { 1, 0, 0, 0, 0, 0, 0, 0, 0x0b, 0, 0, 1, 0x1a, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff }; u32 l; node *d = n_dict(); u8 *b;
		put(d, "kMDSStoreDevice", n_int(vols[i].dev)); put(d, "kMDSStoreSnapshots", n_data(snap, 24)); put(d, "kMDSStoreSupportsVolFS", n_bool(1)); put(d, "kMDSStoreUUID", n_uuid(vols[i].suuid));
		b = plist_bytes(d, &l); all = realloc(all, tot + l); memcpy(all + tot, b, l); tot += l; free(b); tok[i] = (u64)store_token(i) << 32 | 0x0ade0000UL; }
	xpc_dictionary_set_int64(r, "status", 0); xpc_dictionary_set_data(r, "plistBytes", all, tot); xpc_dictionary_set_data(r, "storeTokens", tok, nvols * 8UL);
}
/* {message: FetchAttributes, fetchParams (md03: [attribute names], {options}), oids (sequences: store << 32 | 0xfec << 16 | n, oids)}: reply {status, plistBytes = [null, [values of oid 1], ...]} (the Mac's reply to mdls) */
static ent_t *by_oid(u64 oid, u32 store) { int i; ent_t *any = NULL; for (i = hoid[hnum(oid)]; i; i = ix[i - 1].onext) { ent_t *e = &ix[i - 1]; if (!e->path || e->oid != oid) continue; if (store_token(e->vol) == store) return e; any = e; } return any; }
#include "importers.h"
#include "items.h"
/* Does a fetch ask for more than the file name index holds?  Only then is an item that was not imported yet imported while the client waits: a query client (mdfind asks for kMDItemPath)
 * must not wait for one importer per hit, which during the first minutes after a start took longer than the client waits. */
static int needs_importer(node *attrs) {
	static const char *const basic[] = { "kMDItemPath", "kMDItemDisplayName", "_kMDItemDisplayNameWithExtensions", "kMDItemAlternateNames", "kMDItemContentType", "kMDItemContentTypeTree", "kMDItemKind", NULL };
	u32 k; int i; for (k = 0; attrs && k < (u32)attrs->nkid; k++) { const char *a = attrs->kid[k]->s; if (!a || !strncmp(a, "kMDItemFS", 9)) continue; for (i = 0; basic[i] && strcmp(a, basic[i]); i++) {} if (!basic[i]) return 1; }
	return 0;
}
static void fetch_reply(xpc_object_t m, xpc_object_t r) {
	unsigned long n = 0, fl = 0; int imp; const u64 *o = xpc_dictionary_get_data(m, "oids", &n); const void *fp = xpc_dictionary_get_data(m, "fetchParams", &fl); node *attrs = fp ? plist_decode(fp, fl, NULL) : NULL, *rows = n_arr(); u32 l, k, i, nw = n / 8;
	add(rows, n_null()); imp = needs_importer(attrs); ixlock();
	for (i = 0; i < nw;) { u32 cnt = o[i] & 0xffff, store = o[i] >> 32; u32 j; for (j = 0; j < cnt && i + 1 + j < nw; j++) { int fso = (store & FS_TOKEN) != 0; ent_t *e = fso ? fsc_find(store, o[i + 1 + j]) : by_oid(o[i + 1 + j], store); node *row = n_arr(); if (e && !fso && imp) import_entry(e);
			for (k = 0; attrs && k < (u32)attrs->nkid; k++) { node *v = e ? (fso ? fs_value(e, attrs->kid[k]->s) : attr_value(e, attrs->kid[k]->s)) : NULL; add(row, v ? v : n_null()); } add(rows, row); }
		i += 1 + cnt; }
	ixunlock(); { u8 *b = plist_bytes(rows, &l); xpc_dictionary_set_int64(r, "status", 0); xpc_dictionary_set_data(r, "plistBytes", b, l); free(b); }
}
extern void xpc_connection_set_target_queue(xpc_object_t, void *);
static void *reqq;
static void xpc_message(xpc_object_t peer, xpc_object_t m) {
		if (xpc_get_type(m) != &_xpc_type_dictionary) return;
		const char *what = xpc_dictionary_get_string(m, "message"); if (logon) { char *dsc = xpc_copy_description(m); out("mds: xpc message \""); out(what ? what : "(none)"); out("\"\n"); if (dsc) { out(dsc); out("\n"); free(dsc); } }
		if (what && !strcmp(what, "openQuery") && getenv("MDS_DUMP")) { unsigned long dl = 0; const void *dp = xpc_dictionary_get_data(m, "params", &dl); int fd = open(getenv("MDS_DUMP"), 0x601, 0600); if (fd >= 0 && dp) { write(fd, dp, dl); close(fd); } }	/* research aid: the query parameters as the client sent them */
		if (what && !strcmp(what, "openQuery")) { xpc_object_t r = xpc_dictionary_create_reply(m); if (r) { xpc_connection_send_message(peer, r); xpc_release(r); } open_query(m); return; }
		if (what && !strcmp(what, "FetchAttributes")) { if (getenv("MDS_DUMP")) { unsigned long dl = 0; const void *dp = xpc_dictionary_get_data(m, "fetchParams", &dl); int fd = open("/root/mds/fetch.bin", 0x601, 0600); if (fd >= 0 && dp) { write(fd, dp, dl); close(fd); } }
			xpc_object_t r = xpc_dictionary_create_reply(m); if (r) { fetch_reply(m, r); xpc_connection_send_message(peer, r); xpc_release(r); } return; }
		if (what && !strcmp(what, "FetchItems")) { xpc_object_t r = xpc_dictionary_create_reply(m); if (r) { items_reply(m, r); xpc_connection_send_message(peer, r); xpc_release(r); } return; }
		if (what && !strcmp(what, "FetchAttributeNames")) { xpc_object_t r = xpc_dictionary_create_reply(m); if (r) { names_reply(m, r); xpc_connection_send_message(peer, r); xpc_release(r); } return; }
		if (0) { if (getenv("MDS_DUMP")) { unsigned long dl = 0; const void *dp = xpc_dictionary_get_data(m, "fetchParams", &dl); int fd = open("/root/mds/items.bin", 0x601, 0600); if (fd >= 0 && dp) { write(fd, dp, dl); close(fd); } } }
		if (what && !strcmp(what, "requestAllStoresProperties")) { xpc_object_t r = xpc_dictionary_create_reply(m); if (r) { stores_reply(r); xpc_connection_send_message(peer, r); xpc_release(r); } return; }
		if (what && !strcmp(what, "GetClientPort")) { xpc_object_t r = xpc_dictionary_create_reply(m); if (!r) return; xpc_dictionary_set_mach_send(r, "clientPort", svc); xpc_connection_send_message(peer, r); xpc_release(r); }
}
static void xpc_peer(xpc_object_t peer) {
	xpc_connection_set_target_queue(peer, reqq); xpc_connection_set_event_handler(peer, ^(xpc_object_t m) { xpc_message(peer, m); ar_reset(); });
	xpc_connection_resume(peer);
}
int main(int argc, char **argv) {
	u32 p; (void)argc; (void)argv;
	logon = getenv("MDS_LOG") != NULL;
	if (bootstrap_check_in(bootstrap_port, "com.apple.metadata.mds.legacy", &legacy)) out("mds: bootstrap_check_in(com.apple.metadata.mds.legacy) failed (raw check-in only through the XPC handshake)\n");
	mach_port_allocate(mach_task_self_, 1, &svc); mach_port_insert_right(mach_task_self_, svc, svc, 20);	/* receive right + a send right that is handed to clients */
	(void)p; (void)pset;
	xpc_object_t l = xpc_connection_create_mach_service("com.apple.metadata.mds", NULL, 1);	/* XPC_CONNECTION_MACH_SERVICE_LISTENER */
	xpc_connection_set_event_handler(l, ^(xpc_object_t peer) { if (xpc_get_type(peer) == &_xpc_type_connection) { if (logon) { u64 tv[2]; char t[80]; gettimeofday(tv, NULL); snprintf(t, sizeof t, "mds: peer connection at %lu.%06lu\n", tv[0] % 1000, tv[1] % 1000000); out(t); } xpc_peer(peer); } else if (logon) { char *d = xpc_copy_description(peer); out("mds: listener event: "); out(d ? d : "?"); out("\n"); } });
	reqq = dispatch_queue_create("mds.requests", NULL); scanq = dispatch_queue_create("mds.scan", NULL); scan_volumes(); importers_start(); ix_build(); xpc_connection_resume(l); if (!getenv("MDS_NO_FSEVENTS")) fs_start(); lg("serving com.apple.metadata.mds, %ld volumes", nvols, 0);
	{	/* the raw MIG ports are served by dispatch sources of the same libdispatch as the XPC listener: a thread blocked in mach_msg beside them lost the listener's wakeups about once in 20 connections (docs/development/MDS.md) */
		u32 ports[2] = { svc, legacy }; int k;
		for (k = 0; k < 2; k++) { u32 pt = ports[k]; void *src; if (!pt) continue; src = dispatch_source_create(&_dispatch_source_type_mach_recv, pt, 0, reqq); dispatch_source_set_event_handler(src, ^{ serve_msgs(pt); }); dispatch_resume(src); }
		dispatch_main();
	}
	return 0;
}
