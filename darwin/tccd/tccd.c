/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * tccd for pearOS: the daemon of Transparency, Consent and Control, wire compatible with the tccd of macOS 26.7.2.
 * `tccd system` takes com.apple.tccd.system (the system instance, root), `tccd` (or `tccd user`) takes com.apple.tccd (one
 * per user), `tccd both` takes both in one process (the lab); `system=NAME` / `user=NAME` serve an instance under another
 * name (the test against Apple's client on a Mac, through a job com.pearos.t.tccd and the IconServices redirect).
 * It answers what Apple's libTCC sends (TCCAccessPreflight, TCCAccessRequest, TCCAccessCheckAuditToken,
 * TCCAccessPreflightWithAuditToken, the tcc_server SPI): every message carries "function" = "TCCAccessRequest",
 * "service", "preflight", "target_token" (null or the 32-byte audit token of another process), "TCCD_MSG_ID".
 * The reply has Apple's keys: result, auth_value, auth_reason, auth_version, prompt_type, preflight_unknown,
 * auth_error_code, auth_error_string.  The management functions of tccutil and System Settings (TCCAccessSetInternal,
 * TCCAccessResetInternal, TCCAccessCopyInformation, TCCAccessCopyInformationForBundle) write and read TCC.db for a client that
 * has Apple's com.apple.private.tcc.manager entitlements (captured with tests in test/mgmt.c).  Every other function gets the empty dictionary that Apple's tccd gives to a
 * client it does not serve.  No message that asks for a reply is left without one.
 * Protocol, evidence and the policy: research/docs/TCC-WIRE.md.  No Apple header or file is used (plain C, the
 * functions of libSystem are declared here).
 *
 * The policy (in the order of Apple's tccd):
 *  1. a service that macOS does not know: auth_error_code 2, "Invalid Service Name: <name>";
 *  2. the code signature of the subject has the entitlement com.apple.private.tcc.allow with the service: allowed,
 *     auth_reason 11 (Entitled);
 *  3. a row of the access table of TCC.db (Apple's SQLite file, the system one for the system instance, the user's
 *     one for the user instance) for the subject's signing identifier (client_type 0) or path (client_type 1);
 *  4. the default of the service on a Mac for a client with no row: "unknown" for a preflight (auth_value 1); for a
 *     request the consent alert (below) for an application with a purpose string, else denied; or the fixed answer of
 *     the services that have a service policy (auth_reason 5).
 */
typedef void *xpc_object_t;
typedef void *dq;
typedef unsigned long size_t;

extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern xpc_object_t xpc_connection_create_mach_service(const char *name, dq q, unsigned long flags);
extern void xpc_connection_resume(xpc_object_t c);
extern void xpc_connection_set_target_queue(xpc_object_t c, dq q);
extern void xpc_connection_send_message(xpc_object_t c, xpc_object_t m);
extern int xpc_connection_get_pid(xpc_object_t c);
extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t m);
extern const char *xpc_dictionary_get_string(xpc_object_t d, const char *k);
extern int xpc_dictionary_get_bool(xpc_object_t d, const char *k);
extern const void *xpc_dictionary_get_data(xpc_object_t d, const char *k, size_t *len);
extern unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_bool(xpc_object_t d, const char *k, int v);
extern void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long v);
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_release(xpc_object_t o);
extern xpc_object_t xpc_retain(xpc_object_t o);
extern void *xpc_get_type(xpc_object_t o);
extern const struct _xpc_type_s _xpc_type_dictionary;
extern void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long v);
extern void xpc_dictionary_set_data(xpc_object_t d, const char *k, const void *p, size_t n);
extern void xpc_dictionary_set_value(xpc_object_t d, const char *k, xpc_object_t v);
extern xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n);
extern xpc_object_t xpc_array_create(const xpc_object_t *o, size_t n);
extern void xpc_array_append_value(xpc_object_t a, xpc_object_t v);
extern size_t xpc_array_get_count(xpc_object_t a);
extern xpc_object_t xpc_array_get_value(xpc_object_t a, size_t i);
extern void *dlopen(const char *path, int mode);
extern void *dlsym(void *h, const char *name);
extern unsigned int notify_post(const char *name);
extern int mkdir(const char *path, int mode);
extern dq dispatch_queue_create(const char *label, void *attr);
extern void dispatch_main(void);
extern void dispatch_async(dq q, void (^b)(void));
extern dq dispatch_get_global_queue(long id, unsigned long flags);
extern void *dispatch_semaphore_create(long v);
extern long dispatch_semaphore_signal(void *s);
extern long dispatch_semaphore_wait(void *s, unsigned long timeout);
extern unsigned long dispatch_time(unsigned long when, long delta);
extern long write(int fd, const void *buf, size_t n);
extern int open(const char *path, int flags, ...);
extern long pread(int fd, void *buf, size_t n, long off);
extern int close(int fd);
extern void *malloc(size_t n);
extern void free(void *p);
extern char *getenv(const char *name);
extern int proc_pidpath(int pid, void *buf, unsigned int size);

/* libsqlite3 (in the dyld cache of the Mac that pearOS runs on): linked weakly, a system without it answers from rules 1, 2 and 4 */
typedef struct sqlite3 sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;
extern int sqlite3_open_v2(const char *path, sqlite3 **db, int flags, const char *vfs) __attribute__((weak_import));
extern int sqlite3_prepare_v2(sqlite3 *db, const char *sql, int n, sqlite3_stmt **st, const char **tail) __attribute__((weak_import));
extern int sqlite3_bind_text(sqlite3_stmt *st, int i, const char *v, int n, void (*d)(void *)) __attribute__((weak_import));
extern int sqlite3_step(sqlite3_stmt *st) __attribute__((weak_import));
extern int sqlite3_column_int(sqlite3_stmt *st, int i) __attribute__((weak_import));
extern int sqlite3_finalize(sqlite3_stmt *st) __attribute__((weak_import));
extern int sqlite3_exec(sqlite3 *db, const char *sql, void *cb, void *arg, char **err) __attribute__((weak_import));
extern int sqlite3_bind_int(sqlite3_stmt *st, int i, int v) __attribute__((weak_import));
extern int sqlite3_bind_blob(sqlite3_stmt *st, int i, const void *v, int n, void (*d)(void *)) __attribute__((weak_import));
extern const unsigned char *sqlite3_column_text(sqlite3_stmt *st, int i) __attribute__((weak_import));
extern const void *sqlite3_column_blob(sqlite3_stmt *st, int i) __attribute__((weak_import));
extern int sqlite3_column_bytes(sqlite3_stmt *st, int i) __attribute__((weak_import));
extern long long sqlite3_column_int64(sqlite3_stmt *st, int i) __attribute__((weak_import));
extern int sqlite3_busy_timeout(sqlite3 *db, int ms) __attribute__((weak_import));
extern int sqlite3_close(sqlite3 *db) __attribute__((weak_import));
extern const char *sqlite3_errmsg(sqlite3 *db) __attribute__((weak_import));

/* the authorization values and reasons of TCC (the auth_value / auth_reason columns of TCC.db and the reply keys) */
enum { AUTH_DENIED = 0, AUTH_UNKNOWN = 1, AUTH_ALLOWED = 2 };
enum { REASON_NONE = 0, REASON_ERROR = 1, REASON_USER_CONSENT = 2, REASON_SYSTEM_SET = 4, REASON_SERVICE_POLICY = 5, REASON_PREFLIGHT_UNKNOWN = 10, REASON_ENTITLED = 11 };

static size_t slen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static void out(const char *s) { write(2, s, slen(s)); }
static int streq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void
outn(long v)
{
	char b[24]; int i = 23;

	b[i] = 0;
	if (v < 0) { out("-"); v = -v; }
	do { b[--i] = '0' + v % 10; v /= 10; } while (v);
	out(b + i);
}

/* The services that tccd of macOS 26.7.2 accepts (every other name: "Invalid Service Name"), with the instance that libTCC sends them to and what the Mac answers to a
 * client that has no row and no entitlement (measured one by one with TCCAccessPreflight, research/docs/TCC-WIRE.md 4): 'U' unknown (the prompt decides), 'D' denied by
 * service policy, 'A' allowed by service policy.  The first character is 's' for the system instance, 'u' for the user instance. */
static const char *const services[] = {
	"sUAccessibility", "sDDeveloperTool", "sUListenEvent", "sUPostEvent", "sURemoteDesktop", "sUScreenCapture", "sDSystemPolicyAllFiles",
	"uUAddressBook", "uUAll", "uUAppleEvents", "uUAudioCapture", "uUBluetoothAlways", "uUCalendar", "uUCamera", "uUContactsFull", "uUContactsLimited",
	"uUEnergyKitGuidance", "uUExternalCameraMedia", "uDFacebook", "uUFileProviderDomain", "uUFileProviderPresence", "uUFocusStatus", "uUGameCenterFriends",
	"uDLinkedIn", "uALiverpool", "uUMediaLibrary", "uUMicrophone", "uUMotion", "uDPasteboard", "uUPhotos", "uUPhotosAdd", "uUPrototype3Rights",
	"uUPrototype4Rights", "uUReminders", "uDShareKit", "uDSinaWeibo", "uUSiri", "uUSpeechRecognition", "uUSystemPolicyAppBundles", "uUSystemPolicyAppData",
	"uUSystemPolicyDesktopFolder", "uUSystemPolicyDeveloperFiles", "uUSystemPolicyDocumentsFolder", "uUSystemPolicyDownloadsFolder",
	"uUSystemPolicyNetworkVolumes", "uUSystemPolicyRemovableVolumes", "uUSystemPolicySysAdminFiles", "uDTencentWeibo", "uDTwitter", "uAUbiquity",
	"uAUserTracking", "uUVirtualMachineNetworking", "uUVoiceBanking", "uUWebBrowserPublicKeyCredential", "uAWebKitIntelligentTrackingPrevention", "uUWillow",
	0
};

static const char *
service_find(const char *name)
{
	int i;

	if (name == 0) return (0);
	for (i = 0; i < 11; i++) if (name[i] != "kTCCService"[i]) return (0);
	for (i = 0; services[i]; i++) if (streq(services[i] + 2, name + 11)) return (services[i]);
	return (0);
}

/* ---- the subject: its executable, the signing identifier and the entitlements of its code signature ---- */

struct subject { int pid; char path[1024]; char ident[256]; char *ents; };

static unsigned int be32(const unsigned char *p) { return (unsigned int)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static unsigned int le32(const unsigned char *p) { return (unsigned int)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }

/* Reads the SuperBlob of LC_CODE_SIGNATURE of the x86_64 slice: the identifier of the CodeDirectory (slot 0) and the XML entitlements (slot 5, magic 0xfade7171) */
static void
subject_signature(struct subject *s)
{
	enum { HSZ = 65536 };				/* the header and every load command (the Dock's take 11856 bytes) */
	unsigned char *h = malloc(HSZ), *sb = 0;
	long base = 0;
	unsigned int i, n, off, sz;
	int fd = open(s->path, 0);

	if (fd < 0 || h == 0) { if (fd >= 0) close(fd); free(h); return; }
	if (pread(fd, h, HSZ, 0) < 32) goto done;
	if (be32(h) == 0xcafebabe) {			/* fat: the x86_64 slice */
		n = be32(h + 4);
		for (i = 0; i < n && 8 + i * 20 + 20 <= HSZ; i++)
			if (be32(h + 8 + i * 20) == 0x01000007) { base = be32(h + 8 + i * 20 + 8); break; }
		if (base == 0 || pread(fd, h, HSZ, base) < 32) goto done;
	}
	if (le32(h) != 0xfeedfacf) goto done;
	n = le32(h + 16); off = 32; sz = 0;
	for (i = 0; i < n && off + 16 <= HSZ; i++) {
		if (le32(h + off) == 0x1d) { sz = le32(h + off + 12); off = le32(h + off + 8); break; }	/* LC_CODE_SIGNATURE: dataoff, datasize */
		off += le32(h + off + 4);
	}
	if (sz < 12 || sz > (1 << 22) || (sb = malloc(sz)) == 0) goto done;
	if (pread(fd, sb, sz, base + off) != (long)sz || be32(sb) != 0xfade0cc0) goto done;
	n = be32(sb + 8);
	for (i = 0; i < n && 12 + i * 8 + 8 <= sz; i++) {
		unsigned int ty = be32(sb + 12 + i * 8), bo = be32(sb + 12 + i * 8 + 4), bl;

		if (bo + 8 > sz) continue;
		bl = be32(sb + bo + 4);
		if (bl > sz - bo) continue;
		if (ty == 0 && be32(sb + bo) == 0xfade0c02 && bl > 24) {		/* CodeDirectory: identOffset at +20 */
			unsigned int io = be32(sb + bo + 20), k;

			for (k = 0; io + k < bl && k + 1 < sizeof(s->ident) && sb[bo + io + k]; k++) s->ident[k] = sb[bo + io + k];
			s->ident[k] = 0;
		} else if (ty == 5 && be32(sb + bo) == 0xfade7171 && s->ents == 0 && (s->ents = malloc(bl - 8 + 1)) != 0) {
			unsigned int k;

			for (k = 0; k < bl - 8; k++) s->ents[k] = sb[bo + 8 + k];
			s->ents[bl - 8] = 0;
		}
	}
done:
	free(sb);
	free(h);
	close(fd);
}

static void
subject_get(struct subject *s, int pid)
{
	s->pid = pid; s->path[0] = 0; s->ident[0] = 0; s->ents = 0;
	if (pid <= 0 || proc_pidpath(pid, s->path, sizeof(s->path)) <= 0) { s->path[0] = 0; return; }
	subject_signature(s);
}

static const char *
find(const char *h, const char *n)
{
	size_t k = slen(n);

	for (; *h; h++) {
		size_t i;

		for (i = 0; i < k && h[i] == n[i]; i++) ;
		if (i == k) return (h);
	}
	return (0);
}

/* The entitlement `key` (an array of service names in the XML plist of the signature) lists `service` */
static int
entitled(const struct subject *s, const char *key, const char *service)
{
	char k[160], v[160];
	const char *p, *e;
	size_t i, j;

	if (s->ents == 0) return (0);
	for (i = 0, j = 0; "<key>"[j]; j++) k[i++] = "<key>"[j];
	for (j = 0; key[j] && i < 140; j++) k[i++] = key[j];
	for (j = 0; "</key>"[j]; j++) k[i++] = "</key>"[j];
	k[i] = 0;
	for (i = 0, j = 0; "<string>"[j]; j++) v[i++] = "<string>"[j];
	for (j = 0; service[j] && i < 140; j++) v[i++] = service[j];
	for (j = 0; "</string>"[j]; j++) v[i++] = "</string>"[j];
	v[i] = 0;
	if ((p = find(s->ents, k)) == 0) return (0);
	p += slen(k);
	while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
	if (find(p, "<array>") != p) return (0);
	if ((e = find(p, "</array>")) == 0) return (0);
	return ((p = find(p, v)) != 0 && p < e);
}

/* A boolean entitlement of the signature ("<key>K</key> <true/>") */
static int
entitled_bool(const struct subject *s, const char *key)
{
	const char *p;

	if (s->ents == 0 || (p = find(s->ents, key)) == 0) return (0);
	p += slen(key);
	if (find(p, "</key>") != p) return (0);
	p += 6;
	while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
	return (find(p, "<true/>") == p);
}

/* May the client manage this service?  As Apple's tccd (measured on macOS 26.7.2, test/mgmt.c): com.apple.private.tcc.manager allows every
 * management call; else com.apple.private.tcc.manager.access.{read,modify,delete} (an array of services, kTCCServiceAll for every one)
 * allows the information, set and reset calls respectively. */
static int
may_manage(const struct subject *s, const char *key, const char *service)
{
	return (entitled_bool(s, "com.apple.private.tcc.manager") || entitled(s, key, "kTCCServiceAll") || (service != 0 && entitled(s, key, service)));
}

/* ---- TCC.db: Apple's file (SQLite, table access) ---- */

static const char *dbpath;	/* -check ... DB or TCCD_DB: a database file instead of Apple's place */

static size_t
cat(char *d, size_t i, size_t max, const char *s)
{
	while (*s && i + 1 < max) d[i++] = *s++;
	d[i] = 0;
	return (i);
}

static int
db_path(char *path, size_t max, int sysinst, int create)
{
	const char *home = "", *rel = "/Library/Application Support/com.apple.TCC/TCC.db", *override = dbpath ? dbpath : getenv("TCCD_DB");
	size_t i;

	if (override != 0) { cat(path, 0, max, override); return (1); }
	if (!sysinst && ((home = getenv("HOME")) == 0 || slen(home) > 900)) return (0);
	i = cat(path, 0, max, home);
	cat(path, i, max, rel);
	if (create) {				/* /Library/Application Support and com.apple.TCC below the home: made when they are not there */
		size_t j;

		for (j = slen(home) + 1; path[j]; j++)
			if (path[j] == '/') { path[j] = 0; mkdir(path, 0755); path[j] = '/'; }
	}
	return (1);
}

/* The schema of TCC.db of macOS 26.7.2 (admin version 32), as `sqlite3 TCC.db .dump` prints it */
static const char schema[] =
	"CREATE TABLE IF NOT EXISTS admin (key TEXT PRIMARY KEY NOT NULL, value INTEGER NOT NULL);"
	"INSERT OR IGNORE INTO admin VALUES('version',32);"
	"CREATE TABLE IF NOT EXISTS policies (id INTEGER NOT NULL PRIMARY KEY, bundle_id TEXT NOT NULL, uuid TEXT NOT NULL, display TEXT NOT NULL, UNIQUE (bundle_id, uuid));"
	"CREATE TABLE IF NOT EXISTS active_policy (client TEXT NOT NULL, client_type INTEGER NOT NULL, policy_id INTEGER NOT NULL, PRIMARY KEY (client, client_type), FOREIGN KEY (policy_id) REFERENCES policies(id) ON DELETE CASCADE ON UPDATE CASCADE);"
	"CREATE TABLE IF NOT EXISTS access (service TEXT NOT NULL, client TEXT NOT NULL, client_type INTEGER NOT NULL, auth_value INTEGER NOT NULL, auth_reason INTEGER NOT NULL, auth_version INTEGER NOT NULL, csreq BLOB, policy_id INTEGER, indirect_object_identifier_type INTEGER, indirect_object_identifier TEXT NOT NULL DEFAULT 'UNUSED', indirect_object_code_identity BLOB, flags INTEGER, last_modified INTEGER NOT NULL DEFAULT (CAST(strftime('%s','now') AS INTEGER)), pid INTEGER, pid_version INTEGER, boot_uuid TEXT NOT NULL DEFAULT 'UNUSED', last_reminded INTEGER NOT NULL DEFAULT (CAST(strftime('%s','now') AS INTEGER)), PRIMARY KEY (service, client, client_type, indirect_object_identifier), FOREIGN KEY (policy_id) REFERENCES policies(id) ON DELETE CASCADE ON UPDATE CASCADE);"
	"CREATE TABLE IF NOT EXISTS access_overrides (service TEXT NOT NULL PRIMARY KEY);"
	"CREATE TABLE IF NOT EXISTS expired (service TEXT NOT NULL, client TEXT NOT NULL, client_type INTEGER NOT NULL, csreq BLOB, last_modified INTEGER NOT NULL, expired_at INTEGER NOT NULL DEFAULT (CAST(strftime('%s','now') AS INTEGER)), PRIMARY KEY (service, client, client_type));"
	"CREATE TABLE IF NOT EXISTS integrity_flag (key TEXT PRIMARY KEY NOT NULL, value INTEGER NOT NULL);"
	"INSERT OR IGNORE INTO integrity_flag VALUES('integrity_flag',0);"
	"CREATE INDEX IF NOT EXISTS active_policy_id ON active_policy(policy_id);";

static sqlite3 *
db_open(int sysinst, int write_)
{
	char path[1100];
	sqlite3 *db = 0;

	if (sqlite3_open_v2 == 0 || !db_path(path, sizeof(path), sysinst, write_)) return (0);
	if (sqlite3_open_v2(path, &db, write_ ? 6 /* READWRITE | CREATE */ : 1 /* READONLY */, 0) != 0) { if (db) sqlite3_close(db); return (0); }
	sqlite3_busy_timeout(db, 2000);
	if (write_ && sqlite3_exec(db, schema, 0, 0, 0) != 0) { out("tccd: "); out(path); out(": "); out(sqlite3_errmsg(db)); out("\n"); sqlite3_close(db); return (0); }
	return (db);
}

static sqlite3_stmt *
db_prepare(sqlite3 *db, const char *sql, const char *a, const char *b, const char *c)
{
	sqlite3_stmt *st = 0;

	if (sqlite3_prepare_v2(db, sql, -1, &st, 0) != 0) { out("tccd: sqlite: "); out(sqlite3_errmsg(db)); out("\n"); return (0); }
	if (a) sqlite3_bind_text(st, 1, a, -1, 0);
	if (b) sqlite3_bind_text(st, 2, b, -1, 0);
	if (c) sqlite3_bind_text(st, 3, c, -1, 0);
	return (st);
}

/* ---- code requirements (csreq column): Apple's Security.framework, loaded when a row or a client needs it ---- */

typedef const void *cf;
static cf (*cfstr)(cf, const char *, unsigned int), (*cfurl)(cf, const unsigned char *, long, unsigned char), (*cfdata)(cf, const void *, long);
static const unsigned char *(*cfdataptr)(cf);
static long (*cfdatalen)(cf), (*cfarraycount)(cf);
static cf (*cfarrayat)(cf, long), (*cfurlstr)(cf);
static int (*cfcstr)(cf, char *, long, unsigned int);
static void (*cfrelease)(cf);
static int (*seccode)(cf, unsigned int, cf *), (*secdr)(cf, unsigned int, cf *), (*secdata)(cf, unsigned int, cf *), (*secstring)(cf, unsigned int, cf *),
    (*secreq)(cf, unsigned int, cf *), (*seccheck)(cf, unsigned int, cf);
static cf (*lsurls)(cf, cf *);

static int
frameworks(void)
{
	static int state;
	void *c, *s, *l;

	if (state) return (state > 0);
	state = -1;
	c = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", 2);
	s = dlopen("/System/Library/Frameworks/Security.framework/Security", 2);
	l = dlopen("/System/Library/Frameworks/CoreServices.framework/CoreServices", 2);
	if (c == 0 || s == 0) return (0);
	cfstr = dlsym(c, "CFStringCreateWithCString"); cfurl = dlsym(c, "CFURLCreateFromFileSystemRepresentation"); cfdata = dlsym(c, "CFDataCreate");
	cfdataptr = dlsym(c, "CFDataGetBytePtr"); cfdatalen = dlsym(c, "CFDataGetLength"); cfarraycount = dlsym(c, "CFArrayGetCount");
	cfarrayat = dlsym(c, "CFArrayGetValueAtIndex"); cfurlstr = dlsym(c, "CFURLGetString"); cfcstr = dlsym(c, "CFStringGetCString"); cfrelease = dlsym(c, "CFRelease");
	seccode = dlsym(s, "SecStaticCodeCreateWithPath"); secdr = dlsym(s, "SecCodeCopyDesignatedRequirement"); secdata = dlsym(s, "SecRequirementCopyData");
	secstring = dlsym(s, "SecRequirementCopyString"); secreq = dlsym(s, "SecRequirementCreateWithData"); seccheck = dlsym(s, "SecStaticCodeCheckValidity");
	if (l) lsurls = dlsym(l, "LSCopyApplicationURLsForBundleIdentifier");
	state = 1;
	return (1);
}

/* The designated requirement of the program at path, as the blob of the csreq column (malloc'd; 0 for unsigned code) */
static unsigned char *
requirement_of(const char *path, long *len)
{
	cf url, code = 0, req = 0, data = 0;
	unsigned char *r = 0;

	*len = 0;
	if (!frameworks() || (url = cfurl(0, (const unsigned char *)path, (long)slen(path), 0)) == 0) return (0);
	if (seccode(url, 0, &code) == 0 && secdr(code, 0, &req) == 0 && secdata(req, 0, &data) == 0 && (r = malloc((size_t)cfdatalen(data))) != 0) {
		long i;

		*len = cfdatalen(data);
		for (i = 0; i < *len; i++) r[i] = cfdataptr(data)[i];
	}
	if (data) cfrelease(data);
	if (req) cfrelease(req);
	if (code) cfrelease(code);
	cfrelease(url);
	return (r);
}

/* Does the program at path satisfy the csreq blob of a row?  (no Security.framework: the row stands, as before) */
static int
requirement_holds(const char *path, const void *blob, long len)
{
	cf url, data, req = 0, code = 0;
	int ok = 0;

	if (!frameworks() || path[0] == 0) return (1);
	if ((url = cfurl(0, (const unsigned char *)path, (long)slen(path), 0)) == 0) return (0);
	data = cfdata(0, blob, len);
	if (secreq(data, 0, &req) == 0 && seccode(url, 0, &code) == 0) ok = seccheck(code, 0, req) == 0;
	if (code) cfrelease(code);
	if (req) cfrelease(req);
	cfrelease(data);
	cfrelease(url);
	return (ok);
}

/* The file URL of the application with this bundle identifier (LaunchServices), for the information replies */
static int
bundle_url(const char *ident, char *buf, long max)
{
	cf id, urls;
	int ok = 0;

	if (!frameworks() || lsurls == 0) return (0);
	id = cfstr(0, ident, 0x08000100 /* UTF-8 */);
	if ((urls = lsurls(id, 0)) != 0) {
		if (cfarraycount(urls) > 0) ok = cfcstr(cfurlstr(cfarrayat(urls, 0)), buf, max, 0x08000100);
		cfrelease(urls);
	}
	cfrelease(id);
	return (ok);
}

/* The same, given up after two seconds: a LaunchServices database that does not answer must not stop the daemon (the client then gets the entry without "bundle") */
static int
bundle_url_wait(const char *ident, char *buf, long max)
{
	struct q { char ident[256], url[1100]; int ok; } *w = malloc(sizeof(*w));
	void *done;
	size_t i;

	if (w == 0 || (done = dispatch_semaphore_create(0)) == 0) return (0);
	for (i = 0; ident[i] && i < sizeof(w->ident) - 1; i++) w->ident[i] = ident[i];
	w->ident[i] = 0; w->ok = 0;
	dispatch_async(dispatch_get_global_queue(0, 0), ^{ w->ok = bundle_url(w->ident, w->url, sizeof(w->url)); dispatch_semaphore_signal(done); });
	if (dispatch_semaphore_wait(done, dispatch_time(0, 2000000000L)) != 0) { out("tccd: LaunchServices does not answer\n"); return (0); }	/* w stays: the request may still finish */
	i = 0;
	if (w->ok) { for (; w->url[i] && (long)i < max - 1; i++) buf[i] = w->url[i]; }
	buf[i] = 0;
	free(w);
	return (i != 0);
}

static int
db_lookup(const struct subject *s, const char *service, int sysinst, int *value, int *reason)
{
	sqlite3 *db;
	sqlite3_stmt *st;
	int found = 0, rc;

	if ((db = db_open(sysinst, 0)) == 0) return (0);
	st = db_prepare(db, "SELECT auth_value, auth_reason, csreq FROM access WHERE service = ?1 AND indirect_object_identifier = 'UNUSED' AND "
	    "((client_type = 0 AND client = ?2) OR (client_type = 1 AND client = ?3)) ORDER BY client_type", service, s->ident, s->path);
	while (st != 0 && !found && (rc = sqlite3_step(st)) != 101 /* SQLITE_DONE */) {
		const void *blob;
		int n;

		if (rc != 100 /* SQLITE_ROW */) { out("tccd: sqlite error "); outn(rc); out("\n"); break; }
		blob = sqlite3_column_blob(st, 2);
		n = sqlite3_column_bytes(st, 2);
		if (blob != 0 && n > 0 && !requirement_holds(s->path, blob, n)) { out("tccd: "); out(s->path); out(": does not satisfy the code requirement of its row\n"); continue; }
		*value = sqlite3_column_int(st, 0); *reason = sqlite3_column_int(st, 1); found = 1;
	}
	if (st) sqlite3_finalize(st);
	sqlite3_close(db);
	return (found);
}

/* ---- management: set, reset, information (tccutil, System Settings > Privacy & Security) ---- */

/* TCCAccessSetInternal: a row with auth_reason 4 (System Set), as Apple's tccd writes it for a manager: bundle clients without a csreq,
 * path clients with the designated requirement of the program */
static int
db_set(const char *service, const char *client, int type, int granted, const void *csreq, long cslen, int sysinst)
{
	sqlite3 *db;
	sqlite3_stmt *st;
	unsigned char *own = 0;
	int ok = 0;

	if (csreq == 0 && type == 1 && (own = requirement_of(client, &cslen)) != 0) csreq = own;
	if ((db = db_open(sysinst, 1)) != 0) {
		st = db_prepare(db, "INSERT OR REPLACE INTO access (service, client, client_type, auth_value, auth_reason, auth_version, csreq, indirect_object_identifier_type, flags) "
		    "VALUES (?1, ?2, ?3, ?4, 4, 1, ?5, 0, 0)", service, client, 0);
		if (st) {
			sqlite3_bind_int(st, 3, type);
			sqlite3_bind_int(st, 4, granted ? AUTH_ALLOWED : AUTH_DENIED);
			if (csreq) sqlite3_bind_blob(st, 5, csreq, (int)cslen, 0);
			ok = sqlite3_step(st) == 101;
			sqlite3_finalize(st);
		}
		sqlite3_close(db);
	}
	free(own);
	return (ok);
}

/* TCCAccessResetInternal: the rows of a service (kTCCServiceAll: every one), of one client or of all */
static int
db_reset(const char *service, const char *client, int type, int sysinst)
{
	sqlite3 *db;
	sqlite3_stmt *st;
	int ok = 0, all = streq(service, "kTCCServiceAll");

	if ((db = db_open(sysinst, 1)) == 0) return (0);
	st = db_prepare(db, client ? "DELETE FROM access WHERE (?1 = 'kTCCServiceAll' OR service = ?1) AND client = ?2 AND client_type = ?3" :
	    "DELETE FROM access WHERE ?1 = 'kTCCServiceAll' OR service = ?1", all ? "kTCCServiceAll" : service, client, 0);
	if (st) {
		if (client) sqlite3_bind_int(st, 3, type);
		ok = sqlite3_step(st) == 101;
		sqlite3_finalize(st);
	}
	sqlite3_close(db);
	return (ok);
}

static void
set_common(xpc_object_t d, sqlite3_stmt *st, int first)
{
	/* columns first.. : auth_value, auth_reason, auth_version, last_modified */
	int v = sqlite3_column_int(st, first);

	xpc_dictionary_set_bool(d, "has_prompted_for_allow", 0);
	xpc_dictionary_set_uint64(d, "auth_value", (unsigned long)v);
	xpc_dictionary_set_uint64(d, "auth_reason", (unsigned long)sqlite3_column_int(st, first + 1));
	xpc_dictionary_set_uint64(d, "auth_version", (unsigned long)sqlite3_column_int(st, first + 2));
	xpc_dictionary_set_int64(d, "last_modified", (long)sqlite3_column_int64(st, first + 3));
	xpc_dictionary_set_bool(d, "granted", v == AUTH_ALLOWED || v == 3);
	xpc_dictionary_set_bool(d, "TCCD_MSG_ALLOW_STANDARD_USER_TO_SET_SYSTEM_SERVICE", 0);
}

/* TCCAccessCopyInformation: "clients", one dictionary per row of the service */
static void
info_service(xpc_object_t r, const char *service, int sysinst)
{
	xpc_object_t list = xpc_array_create(0, 0);
	sqlite3 *db = db_open(sysinst, 0);
	sqlite3_stmt *st = db ? db_prepare(db, "SELECT client, client_type, csreq, auth_value, auth_reason, auth_version, last_modified FROM access "
	    "WHERE service = ?1 AND indirect_object_identifier = 'UNUSED'", service, 0, 0) : 0;

	while (st != 0 && sqlite3_step(st) == 100) {
		const char *client = (const char *)sqlite3_column_text(st, 0);
		int type = sqlite3_column_int(st, 1), n;
		const void *blob = sqlite3_column_blob(st, 2);
		xpc_object_t d = xpc_dictionary_create(0, 0, 0), id = xpc_dictionary_create(0, 0, 0);

		n = sqlite3_column_bytes(st, 2);
		if (client == 0) client = "";
		set_common(d, st, 3);
		xpc_dictionary_set_uint64(d, "session_pid", 0);
		xpc_dictionary_set_uint64(d, "session_pid_version", 0);
		xpc_dictionary_set_string(d, "session_boot_UUID", "UNUSED");
		xpc_dictionary_set_uint64(id, "TCCD_MSG_IDENTITY_TYPE_KEY", (unsigned long)type);
		xpc_dictionary_set_string(id, "TCCD_MSG_IDENTITY_ID_KEY", client);
		xpc_dictionary_set_uint64(id, "TCCD_MSG_IDENTITY_VERIFIER_TYPE_KEY", blob != 0 && n > 0);
		if (blob != 0 && n > 0) {
			cf data, req = 0, str = 0;
			char text[1024];

			xpc_dictionary_set_data(d, "code_requirement", blob, (size_t)n);
			if (frameworks()) {
				data = cfdata(0, blob, n);
				if (secreq(data, 0, &req) == 0 && secstring(req, 0, &str) == 0 && cfcstr(str, text, sizeof(text), 0x08000100))
					xpc_dictionary_set_data(id, "TCCD_MSG_IDENTITY_VERIFIER_CODE_REQUIREMENT_KEY", text, slen(text) + 1);
				if (str) cfrelease(str);
				if (req) cfrelease(req);
				cfrelease(data);
			}
		}
		if (type == 1) xpc_dictionary_set_string(d, "path", client);
		else {
			xpc_dictionary_set_string(d, "bundle_id", client);
		}
		xpc_dictionary_set_value(d, "TCC_MSG_REQUEST_AUTHORIZATION_SUBJECT_IDENTITY_DICTIONARY_KEY", id);
		xpc_array_append_value(list, d);
		xpc_release(id);
		xpc_release(d);
	}
	if (st) sqlite3_finalize(st);
	if (db) sqlite3_close(db);
	{		/* the applications' URLs are asked of LaunchServices with the database closed (the request may take long) */
		size_t i, n = xpc_array_get_count(list);

		for (i = 0; i < n; i++) {
			xpc_object_t d = xpc_array_get_value(list, i);
			const char *ident = xpc_dictionary_get_string(d, "bundle_id");
			char url[1100];

			if (ident != 0 && bundle_url_wait(ident, url, sizeof(url))) xpc_dictionary_set_string(d, "bundle", url);
		}
	}
	xpc_dictionary_set_value(r, "clients", list);
	xpc_release(list);
}

/* TCCAccessCopyInformationForBundle: "services", one dictionary per row of the client */
static void
info_client(xpc_object_t r, const char *client, int type, int sysinst)
{
	xpc_object_t list = xpc_array_create(0, 0);
	sqlite3 *db = db_open(sysinst, 0);
	sqlite3_stmt *st = db ? db_prepare(db, "SELECT service, auth_value, auth_reason, auth_version, last_modified FROM access "
	    "WHERE client = ?1 AND client_type = ?2 AND indirect_object_identifier = 'UNUSED'", client, 0, 0) : 0;

	if (st) sqlite3_bind_int(st, 2, type);
	while (st != 0 && sqlite3_step(st) == 100) {
		const char *service = (const char *)sqlite3_column_text(st, 0);
		xpc_object_t d = xpc_dictionary_create(0, 0, 0);

		set_common(d, st, 1);
		xpc_dictionary_set_string(d, "service", service ? service : "");
		xpc_array_append_value(list, d);
		xpc_release(d);
	}
	if (st) sqlite3_finalize(st);
	if (db) sqlite3_close(db);
	xpc_dictionary_set_value(r, "services", list);
	xpc_release(list);
}

/* The management functions.  A client without the entitlement, or an unknown service, gets the empty dictionary, as from Apple's tccd */
static void
manage(xpc_object_t peer, xpc_object_t m, xpc_object_t r, const char *fn, int sysinst)
{
	const char *service = xpc_dictionary_get_string(m, "service"), *client = xpc_dictionary_get_string(m, "client"), *ctype = xpc_dictionary_get_string(m, "client_type");
	int type = ctype != 0 && streq(ctype, "path"), all = service != 0 && streq(service, "kTCCServiceAll"), ok = 0;
	const char *key;
	struct subject req;

	if (streq(fn, "TCCAccessSetInternal")) key = "com.apple.private.tcc.manager.access.modify";
	else if (streq(fn, "TCCAccessResetInternal")) key = "com.apple.private.tcc.manager.access.delete";
	else key = "com.apple.private.tcc.manager.access.read";
	subject_get(&req, xpc_connection_get_pid(peer));
	if (!may_manage(&req, key, service)) { out("tccd: "); out(fn); out(": "); out(req.path); out(" is not a manager\n"); }
	else if (streq(fn, "TCCAccessCopyInformationForBundle")) {
		if (client) info_client(r, client, type, sysinst);
	} else if (service == 0 || (!all && service_find(service) == 0)) {
		out("tccd: "); out(fn); out(": invalid service\n");
	} else if (streq(fn, "TCCAccessCopyInformation")) {
		info_service(r, service, sysinst);
	} else if (streq(fn, "TCCAccessSetInternal")) {
		size_t cl = 0;
		const void *csreq = xpc_dictionary_get_data(m, "code_requirement", &cl);

		if (client != 0 && !all && (ok = db_set(service, client, type, xpc_dictionary_get_bool(m, "granted"), csreq, (long)cl, sysinst))) xpc_dictionary_set_bool(r, "result", 1);
	} else if ((ok = db_reset(service, client, type, sysinst)))
		xpc_dictionary_set_bool(r, "result", 1);
	if (ok) notify_post("com.apple.tcc.access.changed");
	out("tccd: "); out(fn); out(" "); out(service ? service : "-"); out(" "); out(client ? client : "-"); out(ok ? ": done\n" : "\n");
	free(req.ents);
}

/* ---- the answers ---- */

static void
reply_auth(xpc_object_t r, int value, int reason, int preflight)
{
	if (value == AUTH_UNKNOWN && preflight) {
		xpc_dictionary_set_bool(r, "preflight_unknown", 1);
	} else {
		xpc_dictionary_set_bool(r, "result", value == AUTH_ALLOWED || value == 3 /* limited */);
	}
	xpc_dictionary_set_uint64(r, "auth_value", (unsigned long)value);
	xpc_dictionary_set_uint64(r, "auth_reason", (unsigned long)reason);
	xpc_dictionary_set_uint64(r, "auth_version", 1);
	xpc_dictionary_set_uint64(r, "prompt_type", 1);
}

static void
reply_error(xpc_object_t r, int code, const char *text1, const char *text2)
{
	char b[512];
	size_t i = 0, j;

	for (j = 0; text1[j] && i < 250; j++) b[i++] = text1[j];
	for (j = 0; text2 && text2[j] && i < 500; j++) b[i++] = text2[j];
	b[i] = 0;
	xpc_dictionary_set_string(r, "auth_error_string", b);
	xpc_dictionary_set_uint64(r, "auth_error_code", (unsigned long)code);
	xpc_dictionary_set_bool(r, "result", 0);
	xpc_dictionary_set_uint64(r, "auth_value", AUTH_DENIED);
	xpc_dictionary_set_uint64(r, "auth_reason", REASON_ERROR);
	if (code != 2) { xpc_dictionary_set_uint64(r, "auth_version", 1); xpc_dictionary_set_uint64(r, "prompt_type", 1); }
}

/* ---- the consent prompt (tccd of macOS 26.7.2, TCCDRequestContext::presentSynchronousPromptWithHeader:message:..., decompiled; strings of TCC.framework/Localizable.loctable) ----
 * CFUserNotificationCreate(flags 0x20 = no default button): AlertHeader = the service's REQUEST_ACCESS_SERVICE_ sentence, AlertMessage = the application's purpose string,
 * DefaultButtonTitle "Don't Allow", AlternateButtonTitle "Allow"; the answer is stored in TCC.db with auth_reason 2 (user consent).  A service that has a purpose string
 * key is prompted only for an application bundle that has the string; a program without one is denied, as on a Mac.  The five folder services are prompted with or without the string (the key is optional for them,
 * Apple's documentation of NS*FolderUsageDescription / NS*VolumesUsageDescription).  (Not done: screen capture, accessibility, Apple events.) */
static const struct prompt { const char *service, *key, *header; int optional; } prompts[] = {
	{ "kTCCServiceAddressBook", "NSContactsUsageDescription", "would like to access your Contacts." },
	{ "kTCCServiceAudioCapture", "NSAudioCaptureUsageDescription", "would like access to record your system audio." },
	{ "kTCCServiceBluetoothAlways", "NSBluetoothAlwaysUsageDescription", "would like to use Bluetooth." },
	{ "kTCCServiceCalendar", "NSCalendarsUsageDescription", "would like to access your Calendar." },
	{ "kTCCServiceCamera", "NSCameraUsageDescription", "would like to access the Camera." },
	{ "kTCCServiceMediaLibrary", "NSAppleMusicUsageDescription", "would like to access Apple Music, your music and video activity, and your media library." },
	{ "kTCCServiceMicrophone", "NSMicrophoneUsageDescription", "would like to access the Microphone." },
	{ "kTCCServiceMotion", "NSMotionUsageDescription", "would like to access your Motion & Fitness Activity." },
	{ "kTCCServicePhotos", "NSPhotoLibraryUsageDescription", "would like to access your Photo Library." },
	{ "kTCCServicePhotosAdd", "NSPhotoLibraryAddUsageDescription", "would like to add to your Photos." },
	{ "kTCCServiceReminders", "NSRemindersUsageDescription", "would like to access your Reminders." },
	{ "kTCCServiceSpeechRecognition", "NSSpeechRecognitionUsageDescription", "would like to access Speech Recognition." },
	{ "kTCCServiceSystemPolicyDesktopFolder", "NSDesktopFolderUsageDescription", "would like to access files in your Desktop folder.", 1 },
	{ "kTCCServiceSystemPolicyDocumentsFolder", "NSDocumentsFolderUsageDescription", "would like to access files in your Documents folder.", 1 },
	{ "kTCCServiceSystemPolicyDownloadsFolder", "NSDownloadsFolderUsageDescription", "would like to access files in your Downloads folder.", 1 },
	{ "kTCCServiceSystemPolicyNetworkVolumes", "NSNetworkVolumesUsageDescription", "would like to access files on a network volume.", 1 },
	{ "kTCCServiceSystemPolicyRemovableVolumes", "NSRemovableVolumesUsageDescription", "would like to access files on a removable volume.", 1 },
	{ 0, 0, 0 }
};

static void *
cf_symbol(void *cfh, const char *name)
{
	void *p = dlsym(cfh, name);

	return (p ? *(void **)p : 0);
}

/* 1: the user was asked and answered (*allowed); 0: no prompt (not an application with the purpose string, no CoreFoundation, no alert window) */
static int
ask_user(const struct subject *sub, const char *service, int *allowed)
{
	const struct prompt *p = prompts;
	static cf (*bundle_new)(cf, cf), (*bundle_info)(cf, cf), (*dict_new)(cf, long, const void *, const void *);
	static void (*dict_set)(cf, const void *, const void *);
	static cf (*note_new)(cf, double, unsigned long, int *, cf);
	static int (*note_wait)(cf, double, unsigned long *);
	void *h;
	char root[1100], header[640], nm[256];
	const char *app, *next;
	cf url, bundle, why, name, d, note;
	unsigned long flags = 0, type_string;
	static unsigned long (*type_of)(cf), (*string_type)(void);
	size_t i, n;
	int err = 0;

	while (p->service && !streq(p->service, service)) p++;
	if (p->service == 0 || !frameworks()) return (0);
	if ((app = find(sub->path, ".app/Contents/MacOS/")) == 0) return (0);
	while ((next = find(app + 1, ".app/Contents/MacOS/")) != 0) app = next;	/* the innermost application */
	n = (size_t)(app + 4 - sub->path);
	if (n >= sizeof(root)) return (0);
	for (i = 0; i < n; i++) root[i] = sub->path[i];
	root[n] = 0;
	if ((h = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", 2)) == 0) return (0);
	bundle_new = dlsym(h, "CFBundleCreate"); bundle_info = dlsym(h, "CFBundleGetValueForInfoDictionaryKey");
	dict_new = dlsym(h, "CFDictionaryCreateMutable"); dict_set = dlsym(h, "CFDictionarySetValue");
	note_new = dlsym(h, "CFUserNotificationCreate"); note_wait = dlsym(h, "CFUserNotificationReceiveResponse");
	type_of = dlsym(h, "CFGetTypeID"); string_type = dlsym(h, "CFStringGetTypeID");
	if (!bundle_new || !bundle_info || !dict_new || !dict_set || !note_new || !note_wait || !type_of || !string_type) return (0);
	if ((url = cfurl(0, (const unsigned char *)root, (long)n, 1)) == 0) return (0);
	bundle = bundle_new(0, url);
	cfrelease(url);
	if (bundle == 0) return (0);
	type_string = string_type();
	why = bundle_info(bundle, cfstr(0, p->key, 0x08000100));
	if (why != 0 && type_of(why) != type_string) why = 0;
	if (why == 0 && !p->optional) {
		out("tccd: "); out(sub->path); out(": no "); out(p->key); out(" in its Info.plist: denied without a prompt\n");
		cfrelease(bundle);
		return (0);
	}
	name = bundle_info(bundle, cfstr(0, "CFBundleDisplayName", 0x08000100));
	if (name == 0 || type_of(name) != type_string) name = bundle_info(bundle, cfstr(0, "CFBundleName", 0x08000100));
	if (name == 0 || type_of(name) != type_string || !cfcstr(name, nm, sizeof(nm), 0x08000100)) {	/* the bundle's file name without .app */
		const char *b = root, *q;

		for (q = root; *q; q++) if (*q == '/') b = q + 1;
		for (i = 0; b[i] && b + i < root + n - 4 && i < sizeof(nm) - 1; i++) nm[i] = b[i];
		nm[i] = 0;
	}
	i = cat(header, 0, sizeof(header), "\xe2\x80\x9c");
	i = cat(header, i, sizeof(header), nm);
	i = cat(header, i, sizeof(header), "\xe2\x80\x9d ");
	cat(header, i, sizeof(header), p->header);
	d = dict_new(0, 0, dlsym(h, "kCFTypeDictionaryKeyCallBacks"), dlsym(h, "kCFTypeDictionaryValueCallBacks"));
	dict_set(d, cf_symbol(h, "kCFUserNotificationAlertHeaderKey"), cfstr(0, header, 0x08000100));
	if (why) dict_set(d, cf_symbol(h, "kCFUserNotificationAlertMessageKey"), why);
	dict_set(d, cf_symbol(h, "kCFUserNotificationDefaultButtonTitleKey"), cfstr(0, "Don\xe2\x80\x99t Allow", 0x08000100));
	dict_set(d, cf_symbol(h, "kCFUserNotificationAlternateButtonTitleKey"), cfstr(0, "Allow", 0x08000100));
	note = note_new(0, 0, 0x20 /* kCFUserNotificationNoDefaultButtonFlag */, &err, d);
	cfrelease(d);
	cfrelease(bundle);
	if (note == 0 || err != 0) { out("tccd: CFUserNotificationCreate failed\n"); if (note) cfrelease(note); return (0); }
	err = note_wait(note, 0, &flags);
	cfrelease(note);
	if (err != 0) { out("tccd: CFUserNotificationReceiveResponse failed\n"); return (0); }
	if ((flags & 3) == 3) return (0);			/* dismissed without an answer: nothing is stored */
	*allowed = (flags & 3) == 1;				/* the alternate button */
	return (1);
}

/* The answer of the user, stored as Apple's tccd stores it */
static void
db_consent(const struct subject *s, const char *service, int sysinst, int allowed)
{
	sqlite3 *db;
	sqlite3_stmt *st;
	long cslen = 0;
	unsigned char *cs = requirement_of(s->path, &cslen);

	if ((db = db_open(sysinst, 1)) != 0) {
		st = db_prepare(db, "INSERT OR REPLACE INTO access (service, client, client_type, auth_value, auth_reason, auth_version, csreq, indirect_object_identifier_type, flags) "
		    "VALUES (?1, ?2, ?5, ?3, 2, 1, ?4, 0, 0)", service, s->ident[0] ? s->ident : s->path, 0);	/* unsigned code: a path client */
		if (st) {
			sqlite3_bind_int(st, 5, s->ident[0] == 0);
			sqlite3_bind_int(st, 3, allowed ? AUTH_ALLOWED : AUTH_DENIED);
			if (cs) sqlite3_bind_blob(st, 4, cs, (int)cslen, 0);
			if (sqlite3_step(st) == 101) notify_post("com.apple.tcc.access.changed");
			sqlite3_finalize(st);
		}
		sqlite3_close(db);
	}
	free(cs);
}

/* The decision for one subject (rules 2-4 of the header); promptpolicy: TCCD_MSG_MESSAGE_OPTION_REQUEST_PROMPT_POLICY_KEY of the tcc_server SPI (1: do not prompt) */
static int	/* 1: nothing decides: the user is to be asked */
decide(const struct subject *sub, const char *service, const char *ent, int sysinst, int preflight, unsigned long promptpolicy, int *value, int *reason)
{
	if (entitled(sub, "com.apple.private.tcc.allow", service)) { *value = AUTH_ALLOWED; *reason = REASON_ENTITLED; }
	else if (db_lookup(sub, service, sysinst, value, reason)) ;
	else if (ent[1] == 'A') { *value = AUTH_ALLOWED; *reason = REASON_SERVICE_POLICY; }
	else if (ent[1] == 'D') { *value = AUTH_DENIED; *reason = REASON_SERVICE_POLICY; }
	else if (preflight) { *value = AUTH_UNKNOWN; *reason = sysinst ? REASON_SERVICE_POLICY : REASON_NONE; }
	else { *value = AUTH_DENIED; *reason = promptpolicy == 1 ? REASON_PREFLIGHT_UNKNOWN : REASON_SERVICE_POLICY; return (promptpolicy != 1); }
	return (0);
}

static void
log_decision(const struct subject *sub, const char *service, int preflight, int value, int reason)
{
	out("tccd: pid "); outn(sub->pid); out(" "); out(sub->path[0] ? sub->path : "?"); out(" ("); out(sub->ident[0] ? sub->ident : "no identifier"); out(") ");
	out(service); out(preflight ? " preflight" : " request"); out(": auth_value "); outn(value); out(" auth_reason "); outn(reason); out("\n");
}

static int	/* 1: the reply is sent later, by the prompt */
access_request(xpc_object_t peer, xpc_object_t m, xpc_object_t r, int sysinst)
{
	const char *service = xpc_dictionary_get_string(m, "service"), *ent;
	int preflight = xpc_dictionary_get_bool(m, "preflight"), value, reason, rpid = xpc_connection_get_pid(peer), spid = rpid;
	size_t tl = 0;
	const unsigned char *tok = xpc_dictionary_get_data(m, "target_token", &tl);
	struct subject req, sub;

	if ((ent = service_find(service)) == 0) {
		reply_error(r, 2, "Invalid Service Name: ", service ? service : "(null)");
		out("tccd: pid "); outn(rpid); out(" "); out(service ? service : "(no service)"); out(": invalid service\n");
		return (0);
	}
	subject_get(&req, rpid);
	sub = req;
	if (tok != 0 && tl == 32) spid = (int)le32(tok + 20);			/* audit_token_t val[5]: the pid */
	if (spid != rpid) {
		/* checking another process needs com.apple.private.tcc.manager.check-by-audit-token for the service (WindowServer has it for the event and capture services) */
		if (!entitled(&req, "com.apple.private.tcc.manager.check-by-audit-token", service)) {
			reply_error(r, 3, "Requestor is not entitled to check access for accessor ", req.path);
			out("tccd: pid "); outn(rpid); out(" not entitled to check pid "); outn(spid); out("\n");
			free(req.ents);
			return (0);
		}
		subject_get(&sub, spid);
	}
	if (decide(&sub, service, ent, sysinst, preflight, xpc_dictionary_get_uint64(m, "TCCD_MSG_MESSAGE_OPTION_REQUEST_PROMPT_POLICY_KEY"), &value, &reason)) {
		/* the prompt waits for the user: on its own queue (one alert at a time), so that other requests are answered meanwhile */
		struct pending { struct subject sub; char service[96]; } *w = malloc(sizeof(*w));
		static dq ask;

		if (w != 0) {
			if (ask == 0) ask = dispatch_queue_create("com.apple.tccd.prompt", 0);
			w->sub = sub; cat(w->service, 0, sizeof(w->service), service);
			if (sub.ents != req.ents) free(req.ents);
			xpc_retain(peer); xpc_retain(r);
			dispatch_async(ask, ^{
				int v, why, allowed = 0;

				if (!db_lookup(&w->sub, w->service, sysinst, &v, &why)) {	/* an earlier request of the same program may have been answered */
					if (ask_user(&w->sub, w->service, &allowed)) {
						db_consent(&w->sub, w->service, sysinst, allowed);
						v = allowed ? AUTH_ALLOWED : AUTH_DENIED; why = REASON_USER_CONSENT;
					} else { v = AUTH_DENIED; why = REASON_SERVICE_POLICY; }
				}
				reply_auth(r, v, why, 0);
				log_decision(&w->sub, w->service, 0, v, why);
				xpc_connection_send_message(peer, r);
				xpc_release(r); xpc_release(peer);
				free(w->sub.ents); free(w);
			});
			return (1);
		}
	}
	reply_auth(r, value, reason, preflight);
	log_decision(&sub, service, preflight, value, reason);
	if (sub.ents != req.ents) free(sub.ents);
	free(req.ents);
	return (0);
}

static void
handle(xpc_object_t peer, xpc_object_t m, int sysinst)
{
	xpc_object_t r;
	const char *fn;

	if (xpc_get_type(m) != (void *)&_xpc_type_dictionary) return;		/* the end of a connection */
	if ((r = xpc_dictionary_create_reply(m)) == 0) return;			/* a message that wants no answer */
	fn = xpc_dictionary_get_string(m, "function");
	if (fn != 0 && streq(fn, "TCCAccessRequest")) { if (access_request(peer, m, r, sysinst)) { xpc_release(r); return; } }
	else if (fn != 0 && (streq(fn, "TCCAccessSetInternal") || streq(fn, "TCCAccessResetInternal") || streq(fn, "TCCAccessCopyInformation") || streq(fn, "TCCAccessCopyInformationForBundle")))
		manage(peer, m, r, fn, sysinst);
	else { out("tccd: function "); out(fn ? fn : "(none)"); out(": empty answer\n"); }	/* Apple's answer to a function that the client may not call */
	xpc_connection_send_message(peer, r);
	xpc_release(r);
}

/* sysinst: the instance of com.apple.tccd.system (the system TCC.db, auth_reason 5 for "unknown"); else a user's instance */
static void
serve(const char *name, dq q, int sysinst)
{
	xpc_object_t svc = xpc_connection_create_mach_service(name, q, 1 /* XPC_CONNECTION_MACH_SERVICE_LISTENER */);

	xpc_connection_set_event_handler(svc, ^(xpc_object_t peer) {
		if (xpc_get_type(peer) == (void *)&_xpc_type_dictionary) return;	/* an error of the listener */
		xpc_connection_set_target_queue(peer, q);		/* one request at a time: TCC.db is read and written by one thread */
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) { handle(peer, m, sysinst); });
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(svc);
	out("tccd: serving "); out(name); out("\n");
}

int
main(int argc, char **argv)
{
	dq q = dispatch_queue_create("com.apple.tccd", 0);
	int i;

	if (argc >= 4 && streq(argv[1], "-check")) {	/* tccd -check PATH SERVICE [DB]: the answer for an executable, without a client (tests) */
		struct subject s;
		const char *ent = service_find(argv[3]);
		int v, r;

		s.pid = 0; s.ident[0] = 0; s.ents = 0;
		for (i = 0; argv[2][i] && i < 1023; i++) s.path[i] = argv[2][i];
		s.path[i] = 0;
		subject_signature(&s);
		if (argc > 4) dbpath = argv[4];
		out("sqlite: "); out(sqlite3_open_v2 != 0 ? "loaded\n" : "absent\n");
		out("identifier: "); out(s.ident[0] ? s.ident : "(none)"); out("\nentitlements: "); outn(s.ents ? (long)slen(s.ents) : 0); out(" bytes\n");
		if (ent == 0) { out("invalid service\n"); return (1); }
		(void)decide(&s, argv[3], ent, ent[0] == 's', 1, 0, &v, &r);
		out("preflight: auth_value "); outn(v); out(" auth_reason "); outn(r); out("\n");
		return (0);
	}
	if (argc < 2) serve("com.apple.tccd", q, 0);
	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (streq(a, "system") || streq(a, "both")) serve("com.apple.tccd.system", q, 1);
		if (streq(a, "user") || streq(a, "both")) serve("com.apple.tccd", q, 0);
		if (find(a, "system=") == a) serve(a + 7, q, 1);
		if (find(a, "user=") == a) serve(a + 5, q, 0);
	}
	dispatch_main();
	return (0);
}
