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
extern int open(const char *, int, ...); extern int close(int); extern int mkdir(const char *, int); extern int rename(const char *, const char *);
extern int getuid_(void) __asm("_getuid");
extern int stat_(const char *, void *) __asm("_stat$INODE64");
extern int getfsstat_(void *, int, int) __asm("_getfsstat$INODE64");
extern void *malloc(unsigned long); extern void *calloc(unsigned long, unsigned long); extern void *realloc(void *, unsigned long); extern void free(void *);
extern void *memcpy(void *, const void *, unsigned long); extern void *memset(void *, int, unsigned long);
extern unsigned long strlen(const char *); extern int strcmp(const char *, const char *); extern int strncmp(const char *, const char *, unsigned long);
extern char *strchr(const char *, int); extern unsigned long strlcpy(char *, const char *, unsigned long);
extern int snprintf(char *, unsigned long, const char *, ...);
extern char *getenv(const char *); extern u32 arc4random(void);

/* XPC: the client's first call is an XPC message {message = "GetClientPort"} to com.apple.metadata.mds (Metadata.framework, __MDAccessCopyClientPort): libxpc is Apple's/ours, not hand-rolled */
typedef void *xpc_object_t; typedef void (^xpc_handler_t)(xpc_object_t);
extern xpc_object_t xpc_connection_create_mach_service(const char *, void *, u64); extern void xpc_connection_set_event_handler(xpc_object_t, xpc_handler_t); extern void xpc_connection_resume(xpc_object_t);
extern void *xpc_get_type(xpc_object_t); extern const char *xpc_dictionary_get_string(xpc_object_t, const char *); extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t);
extern void xpc_dictionary_set_mach_send(xpc_object_t, const char *, u32); extern void xpc_connection_send_message(xpc_object_t, xpc_object_t); extern void xpc_release(xpc_object_t);
extern xpc_object_t xpc_connection_create_from_endpoint(xpc_object_t); extern xpc_object_t xpc_dictionary_get_value(xpc_object_t, const char *); extern xpc_object_t xpc_dictionary_create(const char *const *, const xpc_object_t *, unsigned long);
extern void xpc_dictionary_set_string(xpc_object_t, const char *, const char *); extern void xpc_dictionary_set_int64(xpc_object_t, const char *, i64); extern void xpc_dictionary_set_data(xpc_object_t, const char *, const void *, unsigned long);
extern char *xpc_copy_description(xpc_object_t); extern const void *xpc_dictionary_get_data(xpc_object_t, const char *, unsigned long *); extern char _xpc_type_connection, _xpc_type_dictionary;
extern int mach_port_insert_right(u32, u32, u32, u32);
static int logon;
static void out(const char *s) { write(2, s, strlen(s)); }
static void lg(const char *fmt, u64 a, u64 b) { char t[300]; if (!logon) return; snprintf(t, sizeof t, fmt, a, b); out("mds: "); out(t); out("\n"); }

#include "mdplist.h"

/* ---------- volumes and the store configuration (/.Spotlight-V100/VolumeConfiguration.plist, as Apple's) ---------- */
#define MAXVOL 16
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
	snprintf(dir, sizeof dir, "%s%s.Spotlight-V100", v->mnt, !strcmp(v->mnt, "/") ? "" : "/"); mkdir(dir, 0700);
	snprintf(f, sizeof f, "%s/Store-V2", dir); mkdir(f, 0700); uuid_str(v->suuid, su); uuid_str(v->vuuid, vu); snprintf(f, sizeof f, "%s/Store-V2/%s", dir, su); mkdir(f, 0770);
	n = snprintf(b, sizeof b, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\">\n<dict>\n"
		"\t<key>Annotations</key>\n\t<dict>\n\t\t<key>DefaultStore_EffectiveSearch</key>\n\t\t<integer>%d</integer>\n\t\t<key>DefaultStore_RequestedSearch</key>\n\t\t<integer>%d</integer>\n\t</dict>\n"
		"\t<key>ConfigurationVolumeUUID</key>\n\t<string>%s</string>\n\t<key>Exclusions</key>\n\t<array>\n\t</array>\n\t<key>Options</key>\n\t<dict>\n\t\t<key>ConfigurationType</key>\n\t\t<string>Default</string>\n\t</dict>\n"
		"\t<key>Stores</key>\n\t<dict>\n\t\t<key>%s</key>\n\t\t<dict>\n\t\t\t<key>IndexVersion</key>\n\t\t\t<integer>102</integer>\n\t\t\t<key>PartialPath</key>\n\t\t\t<string>%s</string>\n\t\t\t<key>PolicyLevel</key>\n\t\t\t<string>%s</string>\n\t\t</dict>\n\t</dict>\n</dict>\n</plist>\n",
		v->policy, v->policy, vu, su, v->mnt, v->level);
	snprintf(t, sizeof t, "%s/VolumeConfiguration.plist.new", dir); snprintf(f, sizeof f, "%s/VolumeConfiguration.plist", dir);
	fd = open(t, 0x601, 0600); if (fd < 0) { lg("cannot write the configuration of %s", (u64)v->mnt, 0); return; } write(fd, b, n); close(fd); rename(t, f);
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
static void scan_volumes(void) {
	const char *env = getenv("MDS_VOLUMES");
	if (env) { char one[1024]; while (*env) { const char *c = strchr(env, ':'); unsigned long n = c ? (unsigned long)(c - env) : strlen(env); if (n >= sizeof one) n = sizeof one - 1; memcpy(one, env, n); one[n] = 0; add_volume(one, "test"); env += n + (c ? 1 : 0); } return; }
	static u8 buf[2168 * 64]; int n = getfsstat_(buf, sizeof buf, 2), i;
	for (i = 0; i < n; i++) { u8 *e = buf + (u64)i * 2168; const char *mnt = (const char *)(e + 88), *fs = (const char *)(e + 72);
		if (!strcmp(fs, "devfs") || !strcmp(fs, "autofs") || !strcmp(fs, "fdescfs") || !strcmp(fs, "tmpfs") || !strcmp(fs, "procfs")) continue; add_volume(mnt, fs); }
}
static vol_t *vol_of(const char *path) {	/* the volume that holds an existing path: longest mount point prefix */
	u8 st[144]; vol_t *best = NULL; int i; unsigned long bl = 0; if (!path[0] || path[0] != '/' || stat_(path, st)) return NULL;
	for (i = 0; i < nvols; i++) { unsigned long l = strlen(vols[i].mnt); if (!strncmp(path, vols[i].mnt, l) && (path[l] == '/' || path[l] == 0 || l == 1) && l >= bl) { best = &vols[i]; bl = l; } }
	return best;
}

/* ---------- the answers ---------- */
static node *store_attributes(vol_t *v) {	/* what Apple's mds answers to mdsCopyStoreAttributes (the Mac's output, test/expected-apple.txt) */
	node *d = n_dict(), *p = n_dict(), *a;
	put(d, "kMDConfigCurrentSearchLevel", n_str(v->level)); put(d, "kMDConfigSearchLevel", n_str(v->level));
	put(p, "kMDSDiskStoreIsLowLatency", n_bool(1)); put(p, "kMDSDiskStorePolicy", n_int(3)); put(p, "kMDSDiskStoreSpindleNumber", n_int(1)); put(p, "kMDSStoreDevice", n_int(v->dev));
	put(p, "kMDSStoreFirmlinkMappings", n_dict()); put(p, "kMDSStoreHasPersistentUUID", n_bool(1)); put(p, "kMDSStoreIsBackup", n_bool(0));
	a = n_arr(); add(a, n_str("kMDQueryScopeComputer")); add(a, n_str("kMDQueryScopeAllIndexed")); add(a, n_str("kMDQueryScopeComputerIndexed")); put(p, "kMDSStoreMetaScopes", a);
	a = n_arr(); add(a, n_str(v->mnt)); put(p, "kMDSStorePathScopes", a);
	put(p, "kMDSStoreSupportsTCC", n_bool(1)); put(p, "kMDSStoreSupportsVolFS", n_bool(1)); put(p, "kMDSStoreUUID", n_uuid(v->suuid)); put(p, "kMDSVolumeUUID", n_uuid(v->vuuid));
	put(d, "kMDStoreProperties", p); return d;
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
static void serve(void) {
	static u32 buf[4096]; u32 rep[32]; u32 *q = buf;
	for (;;) {
		u32 id; if (mach_msg(buf, 2 | 0x100000 | 0x03000000, 0, sizeof buf, pset, 0, 0) != 0) continue;
		id = buf[5]; if (logon) { char t[200]; snprintf(t, sizeof t, "mds: request id %u size %u bits %x local %u (svc %u legacy %u)\n", id, buf[1], buf[0], buf[3], svc, legacy); out(t); if (id > 0x10000000) { u32 i; for (i = 0; i < buf[1] / 4 && i < 40; i++) { snprintf(t, sizeof t, "%08x ", buf[i]); out(t); } out("\n"); } }
		switch (id) {
		case 10031: case 10032: rep_port(rep, q); if (id == 10031 && buf[6] == 1) { u64 a; memcpy(&a, &buf[7], 8); if (a && buf[10]) vm_deallocate(mach_task_self_, a, buf[10]); } break;	/* the client's languages (plist bytes) are not used */
		case 14000: rep_error(rep, q, 0); break;	/* mdsPingServer */
		case 14009: { u32 n = buf[9]; char path[1100]; vol_t *v; if (n > 1024) { rep_error(rep, q, 22); break; } memcpy(path, &buf[10], n); path[n ? n - 1 : 0] = 0; v = vol_of(path);
			if (!v) { rep_error(rep, q, 2); break; } { u32 l; u8 *o = ool_copy(store_attributes(v), &l); rep_ool(rep, q, o, l, 0, 1); } break; }
		case 14012: { u32 l; u8 *o = ool_copy(store_paths(), &l); rep_ool(rep, q, o, l, 0, 0); break; }
		default: rep_error(rep, q, -303); break;	/* MIG_BAD_ID */
		}
		if (buf[2] == 0) continue;
		{ int kr = mach_msg(rep, 1, rep[1], 0, 0, 0, 0); if (kr) { lg("reply failed 0x%lx", (u64)kr, 0); mach_msg_destroy(rep); } }
	}
}
/* openQuery: the client sent {message, streamConnection (an endpoint), params (md03 plist: kMDQueryString, kMDScopeArray, kMDAttributeArray, ...)}; the server connects to the endpoint and sends
 * {message = "queryResults", status, oidVector (xpc data: u64 oids), valueArray (md03 array: one array of attribute values per oid)} (Metadata.framework _MDQueryHandleConnection). */
static void open_query(xpc_object_t m) {
	xpc_object_t ep = xpc_dictionary_get_value(m, "streamConnection"); if (!ep) return;
	xpc_object_t c = xpc_connection_create_from_endpoint(ep); if (!c) return;
	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; }); xpc_connection_resume(c);
	xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0); node *vals = n_arr(), *row = n_arr(); u64 oid = 1; u32 bl;
	add(row, n_str(getenv("MDS_TESTPATH") ? getenv("MDS_TESTPATH") : "/nonexistent")); add(vals, row); u8 *b = plist_bytes(vals, &bl);
	xpc_dictionary_set_string(d, "message", "queryResults"); xpc_dictionary_set_int64(d, "status", 0); xpc_dictionary_set_data(d, "oidVector", &oid, 8); xpc_dictionary_set_data(d, "valueArray", b, bl);
	xpc_connection_send_message(c, d); lg("queryResults sent (%ld bytes of values)", bl, 0);
}
static void xpc_peer(xpc_object_t peer) {
	xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
		if (xpc_get_type(m) != &_xpc_type_dictionary) return;
		const char *what = xpc_dictionary_get_string(m, "message"); if (logon) { char *dsc = xpc_copy_description(m); out("mds: xpc message \""); out(what ? what : "(none)"); out("\"\n"); if (dsc) { out(dsc); out("\n"); free(dsc); } }
		if (what && !strcmp(what, "openQuery") && getenv("MDS_DUMP")) { unsigned long dl = 0; const void *dp = xpc_dictionary_get_data(m, "params", &dl); int fd = open(getenv("MDS_DUMP"), 0x601, 0600); if (fd >= 0 && dp) { write(fd, dp, dl); close(fd); } }	/* research aid: the query parameters as the client sent them */
		if (what && !strcmp(what, "openQuery")) { xpc_object_t r = xpc_dictionary_create_reply(m); if (r) { xpc_connection_send_message(peer, r); xpc_release(r); } open_query(m); return; }
		if (what && !strcmp(what, "GetClientPort")) { xpc_object_t r = xpc_dictionary_create_reply(m); if (!r) return; xpc_dictionary_set_mach_send(r, "clientPort", svc); xpc_connection_send_message(peer, r); xpc_release(r); }
	});
	xpc_connection_resume(peer);
}
int main(int argc, char **argv) {
	u32 p; (void)argc; (void)argv;
	logon = getenv("MDS_LOG") != NULL;
	if (bootstrap_check_in(bootstrap_port, "com.apple.metadata.mds.legacy", &legacy)) out("mds: bootstrap_check_in(com.apple.metadata.mds.legacy) failed (raw check-in only through the XPC handshake)\n");
	mach_port_allocate(mach_task_self_, 1, &svc); mach_port_insert_right(mach_task_self_, svc, svc, 20);	/* receive right + a send right that is handed to clients */
	mach_port_allocate(mach_task_self_, 3, &pset); mach_port_insert_member(mach_task_self_, svc, pset); if (legacy) mach_port_insert_member(mach_task_self_, legacy, pset); (void)p;
	xpc_object_t l = xpc_connection_create_mach_service("com.apple.metadata.mds", NULL, 1);	/* XPC_CONNECTION_MACH_SERVICE_LISTENER */
	xpc_connection_set_event_handler(l, ^(xpc_object_t peer) { if (xpc_get_type(peer) == &_xpc_type_connection) xpc_peer(peer); });
	xpc_connection_resume(l);
	scan_volumes(); lg("serving com.apple.metadata.mds, %ld volumes", nvols, 0);
	serve(); return 0;
}
