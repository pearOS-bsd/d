/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * secinitd for pearOS: the daemon libsecinit (libsystem_secinit, _libsecinit_initializer) asks for the App Sandbox of a program, wire compatible with the
 * secinitd of macOS 26.7.2 (/usr/libexec/secinitd).  Mach service com.apple.secinitd (the user's instance, a LaunchAgent in Apple's system too).
 *
 * The request (type 1, libsecinit _libsecinit_appsandbox): SECINITD_MESSAGE_TYPE_KEY 1, SECINITD_REGISTRATION_MESSAGE_VERSION_NUMBER_KEY 1,
 * ..._IMAGE_PATHS_ARRAY_KEY (the main executable, then every loaded image), ..._DYLD_VARIABLES_KEY (the DYLD_* variables), ..._SHORT_NAME_KEY, ..._IS_PREVIEWABLE.
 * The reply (type 2): SECINITD_REPLY_MESSAGE_VERSION_NUMBER_KEY 2, SECINITD_REPLY_FAILURE_CODE 0; for a program with com.apple.security.app-sandbox also
 * ..._CONTAINER_ROOT_PATH_KEY, ..._CONTAINER_ID_KEY, ..._SANDBOX_PROFILE_DATA_KEY, ..._REQUIRES_MIGRATION_KEY, ..._QTN_PROC_FLAGS_KEY,
 * ..._CONTAINER_ROOT_EXTENSION_KEY and (application groups) ..._TOKENS_KEY.  A failure is type 0x10 with SECINITD_REPLY_FAILURE_CODE and
 * SECINITD_REPLY_MESSAGE_FAILURE_REASON.  Evidence and every measured value: docs development/SECINITD.md.
 *
 * What it does for a program with the App Sandbox entitlement: reads the entitlements of the signature of the program's executable (the Mac: csops by audit
 * token), takes the bundle identifier from the Info.plist of the program (the bundle's, or the one linked into the executable: __TEXT,__info_plist), creates the
 * container ~/Library/Containers/<id> and the group containers in the application-groups entitlement (common/mcm.c: the layout and the metadata of
 * containermanagerd), asks the kernel for the sandbox extension tokens, and builds the sandbox profile blob.  The blob is NOT Seatbelt bytecode (there is no
 * Seatbelt compiler yet): it is the profile of the program in our own text form (see profile_blob), accepted by darwinator's __mac_syscall("Sandbox", 0).
 *
 *   secinitd                    serve com.apple.secinitd
 *   secinitd name=NAME          serve under another name (tests with Apple's libsecinit through the IconServices redirect)
 *   secinitd -check EXECUTABLE  print what the daemon sees in that program: signing identifier, entitlements, bundle identifier, sandbox yes/no
 */
typedef void *xpc_object_t;
typedef void *dq;
typedef unsigned long size_t;
typedef struct { unsigned int val[8]; } audit_token_t;

extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern xpc_object_t xpc_connection_create_mach_service(const char *name, dq q, unsigned long flags);
extern void xpc_connection_resume(xpc_object_t c);
extern void xpc_connection_cancel(xpc_object_t c);
extern void xpc_connection_send_message(xpc_object_t c, xpc_object_t m);
extern int xpc_connection_get_pid(xpc_object_t c);
extern unsigned int xpc_connection_get_euid(xpc_object_t c);
extern void xpc_connection_get_audit_token(xpc_object_t c, audit_token_t *t);
extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t m);
extern xpc_object_t xpc_dictionary_create(const char *const *k, xpc_object_t *v, size_t n);
extern xpc_object_t xpc_dictionary_get_value(xpc_object_t d, const char *k);
extern const char *xpc_dictionary_get_string(xpc_object_t d, const char *k);
extern int xpc_dictionary_get_bool(xpc_object_t d, const char *k);
extern unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_bool(xpc_object_t d, const char *k, int v);
extern void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long v);
extern void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long v);
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_dictionary_set_value(xpc_object_t d, const char *k, xpc_object_t v);
extern xpc_object_t xpc_data_create(const void *p, size_t n);
extern xpc_object_t xpc_array_create(xpc_object_t *v, size_t n);
extern void xpc_array_set_string(xpc_object_t a, size_t i, const char *s);
extern size_t xpc_array_get_count(xpc_object_t a);
extern const char *xpc_array_get_string(xpc_object_t a, size_t i);
extern xpc_object_t xpc_create_from_plist(const void *p, size_t n);
extern size_t xpc_dictionary_get_count(xpc_object_t d);
extern int xpc_dictionary_apply(xpc_object_t d, int (^applier)(const char *k, xpc_object_t v));
extern int xpc_bool_get_value(xpc_object_t b);
extern void xpc_release(xpc_object_t o);
extern void *xpc_get_type(xpc_object_t o);
extern const struct _xpc_type_s _xpc_type_connection, _xpc_type_dictionary, _xpc_type_array, _xpc_type_bool, _xpc_type_string;
extern dq dispatch_queue_create(const char *label, void *attr);
extern void dispatch_main(void);
extern long write(int fd, const void *buf, size_t n);
extern long read(int fd, void *buf, size_t n);
extern int open(const char *path, int flags, ...);
extern long pread(int fd, void *buf, size_t n, long off);
extern int close(int fd);
extern void *malloc(size_t n);
extern void *calloc(size_t n, size_t m);
extern void *realloc(void *p, size_t n);
extern void free(void *p);
extern int proc_pidpath(int pid, void *buf, unsigned int size);
extern unsigned int geteuid(void);
extern unsigned int getegid(void);
extern int snprintf(char *, size_t, const char *, ...);
extern char *strerror(int);
extern int *__error(void);
extern int sandbox_check_by_audit_token(audit_token_t t, const char *op, int type, ...);
extern char *sandbox_extension_issue_file_to_process(const char *ext_class, const char *path, unsigned int flags, audit_token_t token);
struct passwd { char *pw_name, *pw_passwd; unsigned int pw_uid, pw_gid; long pw_change; char *pw_class, *pw_gecos, *pw_dir, *pw_shell; long pw_expire; };
extern struct passwd *getpwuid(unsigned int uid);
extern void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long v);
extern const void *xpc_dictionary_get_data(xpc_object_t d, const char *k, size_t *len);
extern xpc_object_t xpc_dictionary_get_dictionary(xpc_object_t d, const char *k);
/* struct stat with 64 bit inodes (the layout st_mode_of / st_uid_of read): the plain symbol of libSystem is the old 32 bit inode layout */
extern int lstat(const char *path, void *st) __asm("_lstat$INODE64");
extern int stat(const char *path, void *st) __asm("_stat$INODE64");
extern int symlink(const char *target, const char *path);
extern int rename(const char *from, const char *to);
extern int chmod(const char *path, unsigned short mode);
extern int chown(const char *path, unsigned int uid, unsigned int gid);
extern int unlink(const char *path);
/* Security.framework (Apple's, from the cache): the authorization of the file operations; weak, so a system without authd answers "Authorization failure." as Apple's does when authd refuses */
struct auth_item { const char *name; size_t valueLength; void *value; unsigned int flags; };
struct auth_rights { unsigned int count; struct auth_item *items; };
extern void *dlopen(const char *path, int mode);
extern void *dlsym(void *h, const char *name);

#include "../common/mcm.h"
#include "../common/csent.h"

#define SANDBOX_EXTENSION_NOFOLLOW 32		/* the value of the constant in libsystem_sandbox (measured on the Mac) */
#define FAIL_MSG 0x10				/* SECINITD_MESSAGE_TYPE_KEY of a failure reply */
#define OK_MSG 2

static size_t slen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static void out(const char *s) { write(2, s, slen(s)); }
static int streq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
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
static unsigned int le32(const unsigned char *p) { return (unsigned int)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }
static unsigned int be32(const unsigned char *p) { return (unsigned int)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

/* ---- what the daemon knows of a program ---- */

struct prog {
	char path[1024];
	char ident[256];		/* signing identifier */
	char bundle_id[256];		/* CFBundleIdentifier of the Info.plist of the program */
	char *ents_xml;
	xpc_object_t ents;		/* the entitlements as an xpc dictionary */
	xpc_object_t info;		/* Info.plist as an xpc dictionary */
};

static char *
slurp(const char *path, size_t *n)
{
	char *b;
	long r, got = 0;
	size_t cap = 1 << 16;
	int fd = open(path, 0);

	if (fd < 0) return (0);
	if ((b = malloc(cap)) == 0) { close(fd); return (0); }
	while ((r = read(fd, b + got, cap - got - 1)) > 0) {
		got += r;
		if ((size_t)got + 1 >= cap) {
			char *nb;

			if (cap >= (1 << 24) || (nb = realloc(b, cap * 2)) == 0) break;
			b = nb; cap *= 2;
		}
	}
	close(fd);
	b[got] = 0;
	*n = (size_t)got;
	return (b);
}

/* the Info.plist linked into a Mach-O executable: section __TEXT,__info_plist of the x86_64 slice (what `-sectcreate __TEXT __info_plist` and Xcode's CREATE_INFOPLIST_SECTION_IN_BINARY make) */
static char *
macho_info_plist(const char *path, size_t *len)
{
	enum { HSZ = 65536 };
	unsigned char *h = malloc(HSZ);
	char *res = 0;
	long base = 0;
	unsigned int i, n, off;
	int fd = open(path, 0);

	if (fd < 0 || h == 0) { if (fd >= 0) close(fd); free(h); return (0); }
	if (pread(fd, h, HSZ, 0) < 32) goto done;
	if (be32(h) == 0xcafebabe) {
		n = be32(h + 4);
		for (i = 0; i < n && 8 + i * 20 + 20 <= HSZ; i++)
			if (be32(h + 8 + i * 20) == 0x01000007) { base = be32(h + 8 + i * 20 + 8); break; }
		if (base == 0 || pread(fd, h, HSZ, base) < 32) goto done;
	}
	if (le32(h) != 0xfeedfacf) goto done;
	n = le32(h + 16); off = 32;
	for (i = 0; i < n && off + 8 <= HSZ; i++) {
		if (le32(h + off) == 0x19 && off + 72 <= HSZ) {		/* LC_SEGMENT_64: segname at +8, nsects at +64, then the sections (80 bytes each) */
			unsigned int ns = le32(h + off + 64), k;

			for (k = 0; k < ns && off + 72 + (k + 1) * 80 <= HSZ; k++) {
				const unsigned char *s = h + off + 72 + k * 80;

				if (streq((const char *)s, "__info_plist") && streq((const char *)s + 16, "__TEXT")) {
					unsigned int so = le32(s + 48);
					unsigned long ssz = le32(s + 40);	/* size (64 bit at +40) */

					if (ssz > 0 && ssz < (1 << 22) && (res = malloc(ssz + 1)) != 0) {
						if (pread(fd, res, ssz, base + so) != (long)ssz) { free(res); res = 0; }
						else { res[ssz] = 0; *len = ssz; }
					}
					goto done;
				}
			}
		}
		off += le32(h + off + 4);
	}
done:
	close(fd);
	free(h);
	return (res);
}

static void
prog_info(struct prog *p)
{
	char ip[1100], *b = 0;
	size_t n = 0;
	const char *m = find(p->path, "/Contents/MacOS/");

	if (m != 0) {					/* an app, XPC service or plug-in bundle: its Contents/Info.plist */
		size_t k = (size_t)(m - p->path);

		if (k + 24 < sizeof(ip)) {
			size_t i;

			for (i = 0; i < k; i++) ip[i] = p->path[i];
			ip[k] = 0;
			snprintf(ip + k, sizeof(ip) - k, "/Contents/Info.plist");
			b = slurp(ip, &n);
		}
	}
	if (b == 0) b = macho_info_plist(p->path, &n);
	if (b != 0 && n > 0) {
		p->info = xpc_create_from_plist(b, n);
		if (p->info != 0 && xpc_get_type(p->info) == (void *)&_xpc_type_dictionary) {
			const char *id = xpc_dictionary_get_string(p->info, "CFBundleIdentifier");

			if (id != 0 && slen(id) < sizeof(p->bundle_id)) snprintf(p->bundle_id, sizeof(p->bundle_id), "%s", id);
		}
	}
	free(b);
}

static void
prog_get(struct prog *p, int pid, const char *fallback_path)
{
	p->path[0] = 0; p->ident[0] = 0; p->bundle_id[0] = 0; p->ents_xml = 0; p->ents = 0; p->info = 0;
	if (pid > 0 && proc_pidpath(pid, p->path, sizeof(p->path)) > 0) ;
	else if (fallback_path != 0 && slen(fallback_path) < sizeof(p->path)) snprintf(p->path, sizeof(p->path), "%s", fallback_path);
	else return;
	p->ents_xml = csent_xml(p->path, p->ident, sizeof(p->ident));
	if (p->ents_xml != 0) p->ents = xpc_create_from_plist(p->ents_xml, slen(p->ents_xml));
	prog_info(p);
}

static void
prog_free(struct prog *p)
{
	free(p->ents_xml);
	if (p->ents) xpc_release(p->ents);
	if (p->info) xpc_release(p->info);
}

static int
ent_true(struct prog *p, const char *key)
{
	xpc_object_t v;

	if (p->ents == 0 || (v = xpc_dictionary_get_value(p->ents, key)) == 0 || xpc_get_type(v) != (void *)&_xpc_type_bool) return (0);
	return (xpc_bool_get_value(v) != 0);
}

/* ---- the profile of the program (our text form, not Seatbelt bytecode) ---- */

struct sbuf { char *p; size_t n, cap; };
static void
sb_add(struct sbuf *b, const char *fmt, const char *a, const char *c)
{
	char t[2300];
	size_t k = (size_t)snprintf(t, sizeof(t), fmt, a ? a : "", c ? c : "");

	if (k >= sizeof(t)) k = sizeof(t) - 1;
	if (b->n + k + 1 > b->cap) {
		char *np = realloc(b->p, (b->cap = (b->n + k + 1) * 2));

		if (np == 0) return;
		b->p = np;
	}
	for (size_t i = 0; i < k; i++) b->p[b->n + i] = t[i];
	b->n += k;
	b->p[b->n] = 0;
}

/* The profile data as we make it: "(pearos-sandbox-profile 1)" then one line per fact the Seatbelt profile of Apple is built from: the parameters of application.sb
 * (application_container, application_bundle_id, _HOME, _UID ...) and the entitlements.  darwinator's __mac_syscall("Sandbox", 0) takes it; nothing enforces it yet. */
static char *
profile_blob(struct prog *p, const char *id, const char *container, unsigned int uid, const char *home, size_t *len)
{
	struct sbuf b = { 0, 0, 0 };
	char u[16];
	__block struct sbuf *bp = &b;

	snprintf(u, sizeof(u), "%u", uid);
	sb_add(&b, "(pearos-sandbox-profile 1)\n", 0, 0);
	sb_add(&b, "(param \"_HOME\" \"%s\")\n", home, 0);
	sb_add(&b, "(param \"_UID\" \"%s\")\n", u, 0);
	sb_add(&b, "(param \"application_bundle_id\" \"%s\")\n", id, 0);
	sb_add(&b, "(param \"application_container\" \"%s\")\n", container, 0);
	sb_add(&b, "(param \"application_container_id\" \"%s\")\n", id, 0);
	if (p->ents != 0) xpc_dictionary_apply(p->ents, ^int(const char *k, xpc_object_t v) {
		if (xpc_get_type(v) == (void *)&_xpc_type_bool) sb_add(bp, "(entitlement \"%s\" %s)\n", k, xpc_bool_get_value(v) ? "true" : "false");
		else sb_add(bp, "(entitlement \"%s\" present)\n", k, 0);
		return (1);
	});
	*len = b.n;
	return (b.p);
}

/* ---- the request ---- */

static void
fail(xpc_object_t r, unsigned long code, const char *fmt, const char *a, long n)
{
	char t[512];

	snprintf(t, sizeof(t), fmt, a ? a : "", n);
	xpc_dictionary_set_uint64(r, "SECINITD_MESSAGE_TYPE_KEY", FAIL_MSG);
	xpc_dictionary_set_uint64(r, "SECINITD_REPLY_FAILURE_CODE", code);
	xpc_dictionary_set_string(r, "SECINITD_REPLY_MESSAGE_FAILURE_REASON", t);
	out("secinitd: registration request failed: (0x10, "); { char c[24]; snprintf(c, sizeof c, "0x%lx", code); out(c); } out(") "); out(t); out("\n");
}

/* the quarantine flags of the process: QTN_FLAG_SANDBOX (2), and 0x10 for a program that may write to the Downloads folder (measured: files.downloads.read-write gives 18, the others 2) */
static unsigned long
qtn_flags(struct prog *p)
{
	return (2 | (ent_true(p, "com.apple.security.files.downloads.read-write") ? 0x10 : 0));
}

static void
register_request(xpc_object_t peer, xpc_object_t m, xpc_object_t r, unsigned int myuid)
{
	struct prog p;
	struct mcm_user u;
	struct passwd *pw;
	xpc_object_t paths, dyld, groups;
	const char *first = 0, *id;
	char container[1200], *blob;
	size_t blen = 0, i;
	audit_token_t tok;
	char *token;
	int pid = xpc_connection_get_pid(peer), err;
	unsigned int euid = xpc_connection_get_euid(peer);

	xpc_dictionary_set_int64(r, "SECINITD_REPLY_MESSAGE_VERSION_NUMBER_KEY", 2);
	xpc_dictionary_set_uint64(r, "SECINITD_REPLY_FAILURE_CODE", 0);
	xpc_dictionary_set_uint64(r, "SECINITD_MESSAGE_TYPE_KEY", OK_MSG);
	if (myuid != 0 && euid != myuid) {
		char t[96];

		snprintf(t, sizeof(t), "Incoming message euid:%u does not match secinitd uid:%u.", euid, myuid);
		fail(r, 0xe, "%s", t, 0);
		return;
	}
	paths = xpc_dictionary_get_value(m, "SECINITD_REGISTRATION_MESSAGE_IMAGE_PATHS_ARRAY_KEY");
	if (paths == 0 || xpc_get_type(paths) != (void *)&_xpc_type_array) { fail(r, 4, "no image paths in message", 0, 0); return; }
	if (xpc_array_get_count(paths) > 0) first = xpc_array_get_string(paths, 0);
	dyld = xpc_dictionary_get_value(m, "SECINITD_REGISTRATION_MESSAGE_DYLD_VARIABLES_KEY");
	if (dyld != 0 && xpc_get_type(dyld) != (void *)&_xpc_type_dictionary) { fail(r, 0xe, "value for dyld_envvars key is not a dictionary; it is %s.", "(not a dictionary)", 0); return; }
	prog_get(&p, pid, first);
	if (p.ents == 0) { fail(r, 9, "Missing or invalid entitlements dictionary.", 0, 0); prog_free(&p); return; }
	if (!ent_true(&p, "com.apple.security.app-sandbox")) { prog_free(&p); out("secinitd: pid "); { char c[16]; snprintf(c, sizeof c, "%d", pid); out(c); } out(" is not sandboxed\n"); return; }
	if (p.bundle_id[0] == 0) {
		fail(r, 0, "Unable to get bundle identifier because Info.plist from code signature information has no value for kCFBundleIdentifierKey.", 0, 0);
		prog_free(&p);
		return;
	}
	id = p.bundle_id;
	pw = getpwuid(myuid != 0 ? myuid : euid);
	if (pw == 0 || pw->pw_dir == 0 || slen(pw->pw_dir) >= sizeof(u.home)) {
		char t[64];

		snprintf(t, sizeof(t), "no home folder for uid %u", euid);
		fail(r, 0, "%s", t, 0);
		prog_free(&p);
		return;
	}
	snprintf(u.home, sizeof(u.home), "%s", pw->pw_dir);
	u.uid = pw->pw_uid; u.gid = pw->pw_gid;
	if ((err = mcm_data_container(&u, id, container, sizeof(container))) != 0) { fail(r, 3, "container creation failed for %s: %d", id, err); prog_free(&p); return; }
	xpc_dictionary_get_value(m, "SECINITD_REGISTRATION_MESSAGE_IS_PREVIEWABLE");
	blob = profile_blob(&p, id, container, u.uid, u.home, &blen);
	xpc_dictionary_get_value(m, "SECINITD_REGISTRATION_MESSAGE_SHORT_NAME_KEY");
	xpc_connection_get_audit_token(peer, &tok);
	if ((token = sandbox_extension_issue_file_to_process("com.apple.sandbox.container", container, SANDBOX_EXTENSION_NOFOLLOW, tok)) == 0) {
		int e = *__error();

		char t[160];

		snprintf(t, sizeof(t), "sandbox_extension_issue_file_to_process() failed for container: %d (%s)", e, strerror(e));
		fail(r, 0xf, "%s", t, 0);
		free(blob); prog_free(&p);
		return;
	}
	xpc_dictionary_set_string(r, "SECINITD_REPLY_MESSAGE_CONTAINER_ROOT_PATH_KEY", container);
	xpc_dictionary_set_string(r, "SECINITD_REPLY_MESSAGE_CONTAINER_ID_KEY", id);
	if (blob != 0) { xpc_object_t d = xpc_data_create(blob, blen); xpc_dictionary_set_value(r, "SECINITD_REPLY_MESSAGE_SANDBOX_PROFILE_DATA_KEY", d); xpc_release(d); }
	xpc_dictionary_set_bool(r, "SECINITD_REPLY_MESSAGE_REQUIRES_MIGRATION_KEY", 0);
	xpc_dictionary_set_uint64(r, "SECINITD_REPLY_MESSAGE_QTN_PROC_FLAGS_KEY", qtn_flags(&p));
	xpc_dictionary_set_string(r, "SECINITD_REPLY_MESSAGE_CONTAINER_ROOT_EXTENSION_KEY", token);
	free(token);
	groups = xpc_dictionary_get_value(p.ents, "com.apple.security.application-groups");
	if (groups != 0 && xpc_get_type(groups) == (void *)&_xpc_type_array && xpc_array_get_count(groups) > 0) {
		xpc_object_t arr = xpc_array_create(0, 0);

		for (i = 0; i < xpc_array_get_count(groups); i++) {
			const char *g = xpc_array_get_string(groups, i);
			char gp[1200], *gt;

			if (g == 0 || mcm_group_container(&u, g, id, gp, sizeof(gp)) != 0) continue;
			if ((gt = sandbox_extension_issue_file_to_process("com.apple.sandbox.application-group", gp, SANDBOX_EXTENSION_NOFOLLOW, tok)) != 0) {
				xpc_array_set_string(arr, (size_t)-1, gt);
				free(gt);
			}
		}
		xpc_dictionary_set_value(r, "SECINITD_REPLY_MESSAGE_TOKENS_KEY", arr);
		xpc_release(arr);
	}
	out("secinitd: pid "); { char c[16]; snprintf(c, sizeof c, "%d", pid); out(c); } out(" "); out(p.path); out(": container "); out(container); out("\n");
	free(blob);
	prog_free(&p);
}


/* ---- com.apple.secinitd.fileoperations: the file operations that a sandboxed program may ask a privileged helper for (symlink in /usr/local/bin, replace a file, set attributes) ----
 * Request: SECINITD_MESSAGE_TYPE_KEY 1 (symlink), 2 (replace file), 3 (set attributes); FILEOP_REQUEST_AUTHORIZATION (32 bytes, an AuthorizationExternalForm), FILEOP_REQUEST_SOURCE,
 * FILEOP_REQUEST_TARGET, FILEOP_REQUEST_ATTRIBUTES (a dictionary: NSFileOwnerAccountID, NSFileGroupOwnerAccountID, NSFilePosixPermissions).  The caller needs the entitlement
 * com.apple.developer.security.privileged-file-operations and the Authorization right com.apple.app-sandbox.{create-symlink,replace-file,set-attributes} (AuthorizationCopyRights,
 * answered by authd).  Reply: FILEOP_REPLY_OSSTATUS and, as a failure, type 0x11 + code + reason (Apple's FILEOP_REPLY_ERROR, an archived NSError, is not made). */
#define S_IFMT_ 0170000
#define S_IFREG_ 0100000
static unsigned int st_mode_of(const unsigned char *st) { return (unsigned int)st[4] | (unsigned int)st[5] << 8; }
static unsigned int st_uid_of(const unsigned char *st) { return (unsigned int)st[16] | (unsigned int)st[17] << 8 | (unsigned int)st[18] << 16 | (unsigned int)st[19] << 24; }
static unsigned int st_gid_of(const unsigned char *st) { return (unsigned int)st[20] | (unsigned int)st[21] << 8 | (unsigned int)st[22] << 16 | (unsigned int)st[23] << 24; }

/* an absolute path of at most 1024 bytes with no "." or ".." component */
static int
fileop_path_ok(const char *p)
{
	const char *c;

	if (p == 0 || slen(p) > 1024 || p[0] != '/') return (0);
	for (c = p; *c; ) {
		const char *e = c;

		while (*e == '/') e++;
		c = e;
		while (*c && *c != '/') c++;
		if (c - e == 1 && e[0] == '.') return (0);
		if (c - e == 2 && e[0] == '.' && e[1] == '.') return (0);
	}
	return (1);
}

static int has_prefix(const char *s, const char *pre) { while (*pre) if (*s++ != *pre++) return (0); return (1); }

static void
fileop_fail(xpc_object_t r, long osstatus, unsigned long code, const char *why)
{
	xpc_dictionary_set_int64(r, "FILEOP_REPLY_OSSTATUS", osstatus);
	xpc_dictionary_set_uint64(r, "SECINITD_MESSAGE_TYPE_KEY", 0x11);
	xpc_dictionary_set_uint64(r, "SECINITD_REPLY_FAILURE_CODE", code);
	xpc_dictionary_set_string(r, "SECINITD_REPLY_MESSAGE_FAILURE_REASON", why);
	out("secinitd: file operation failed: "); out(why); out("\n");
}

static int
fileop_authorize(xpc_object_t m, const char *right, xpc_object_t r)
{
	size_t n = 0;
	const void *form = xpc_dictionary_get_data(m, "FILEOP_REQUEST_AUTHORIZATION", &n);
	void *auth = 0;
	struct auth_item item = { right, 0, 0, 0 };
	struct auth_rights rights = { 1, &item };
	int rc;

	void *sec = dlopen("/System/Library/Frameworks/Security.framework/Versions/A/Security", 1 /* RTLD_LAZY */);
	int (*AuthorizationCreateFromExternalForm)(const void *, void **) = sec ? dlsym(sec, "AuthorizationCreateFromExternalForm") : 0;
	int (*AuthorizationCopyRights)(void *, struct auth_rights *, void *, unsigned int, void *) = sec ? dlsym(sec, "AuthorizationCopyRights") : 0;
	int (*AuthorizationFree)(void *, unsigned int) = sec ? dlsym(sec, "AuthorizationFree") : 0;

	if (form == 0 || n != 32 || AuthorizationCreateFromExternalForm == 0 || AuthorizationCopyRights == 0 || AuthorizationFree == 0) { fileop_fail(r, -60002, 0, "Missing or invalid authorization."); return (0); }
	if ((rc = AuthorizationCreateFromExternalForm(form, &auth)) != 0) { fileop_fail(r, rc, 0, "Missing or invalid authorization."); return (0); }
	rc = AuthorizationCopyRights(auth, &rights, 0, 2 /* kAuthorizationFlagExtendRights */, 0);
	AuthorizationFree(auth, 0);
	if (rc != 0) { fileop_fail(r, rc, 0, "Authorization failure."); return (0); }
	return (1);
}

static void
fileop_request(xpc_object_t peer, xpc_object_t m, xpc_object_t r)
{
	unsigned long type = xpc_dictionary_get_uint64(m, "SECINITD_MESSAGE_TYPE_KEY");
	const char *src = xpc_dictionary_get_string(m, "FILEOP_REQUEST_SOURCE"), *tgt = xpc_dictionary_get_string(m, "FILEOP_REQUEST_TARGET");
	unsigned char st[144];
	audit_token_t tok;
	unsigned int nr = 0x40000000 | 1;		/* SANDBOX_CHECK_NO_REPORT | path filter */

	xpc_dictionary_set_int64(r, "FILEOP_REPLY_OSSTATUS", 22);
	xpc_connection_get_audit_token(peer, &tok);
	if (type == 3) {
		xpc_object_t a;
		const char *k;

		if (!fileop_authorize(m, "com.apple.app-sandbox.set-attributes", r)) return;
		if (!fileop_path_ok(tgt)) { fileop_fail(r, 22, 3, "Invalid target"); return; }
		if (lstat(tgt, st) != 0 || (st_mode_of(st) & S_IFMT_) != S_IFREG_) { fileop_fail(r, 22, 2, "The target does not exist"); return; }
		if (sandbox_check_by_audit_token(tok, "file-write-data", (int)nr, tgt) != 0) { fileop_fail(r, 0, 3, "Sandbox: caller cannot write target"); return; }
		if ((a = xpc_dictionary_get_dictionary(m, "FILEOP_REQUEST_ATTRIBUTES")) == 0) { fileop_fail(r, 22, 4, "Missing attributes"); return; }
		xpc_dictionary_set_int64(r, "FILEOP_REPLY_OSSTATUS", 0);
		{
			xpc_object_t v;
			unsigned int uid = st_uid_of(st), gid = st_gid_of(st);
			int chown_it = 0;

			if ((v = xpc_dictionary_get_value(a, "NSFilePosixPermissions")) != 0) chmod(tgt, (unsigned short)xpc_dictionary_get_uint64(a, "NSFilePosixPermissions"));
			if (xpc_dictionary_get_value(a, "NSFileOwnerAccountID") != 0) { uid = (unsigned int)xpc_dictionary_get_uint64(a, "NSFileOwnerAccountID"); chown_it = 1; }
			if (xpc_dictionary_get_value(a, "NSFileGroupOwnerAccountID") != 0) { gid = (unsigned int)xpc_dictionary_get_uint64(a, "NSFileGroupOwnerAccountID"); chown_it = 1; }
			if (chown_it) chown(tgt, uid, gid);
			(void)k;
		}
		xpc_dictionary_set_uint64(r, "SECINITD_MESSAGE_TYPE_KEY", 0);
		xpc_dictionary_set_uint64(r, "SECINITD_REPLY_FAILURE_CODE", 0);
	} else if (type == 2) {
		unsigned char tst[144];
		int have;

		if (!fileop_authorize(m, "com.apple.app-sandbox.replace-file", r)) return;
		if (!fileop_path_ok(src) || lstat(src, st) != 0 || (st_mode_of(st) & S_IFMT_) != S_IFREG_) { fileop_fail(r, 22, 2, "Invalid source"); return; }
		if (!fileop_path_ok(tgt)) { fileop_fail(r, 22, 3, "Invalid target"); return; }
		if (sandbox_check_by_audit_token(tok, "file-read-data", (int)nr, src) != 0) { fileop_fail(r, 0, 2, "Sandbox: caller cannot read source"); return; }
		have = lstat(tgt, tst) == 0;
		if (have && (st_mode_of(tst) & S_IFMT_) != S_IFREG_) { fileop_fail(r, 22, 2, "Invalid target"); return; }
		if (have) { if (sandbox_check_by_audit_token(tok, "file-write-data", (int)nr, tgt) != 0) { fileop_fail(r, 0, 3, "Sandbox: caller cannot write target"); return; } }
		else {
			int fd = open(tgt, 0x0A01, 0600);		/* O_WRONLY|O_CREAT|O_EXCL: the target is made to see that it can be */

			if (fd < 0) { fileop_fail(r, 22, 3, "Failed to create target"); return; }
			close(fd);
			if (sandbox_check_by_audit_token(tok, "file-write-create", (int)nr, tgt) != 0) { unlink(tgt); fileop_fail(r, 0, 3, "Sandbox: caller cannot create target"); return; }
		}
		xpc_dictionary_set_int64(r, "FILEOP_REPLY_OSSTATUS", 0);
		if (rename(src, tgt) != 0) { fileop_fail(r, *__error(), 3, "Could not replace the target"); return; }
		if (have) { chown(tgt, st_uid_of(tst), st_gid_of(tst)); chmod(tgt, (unsigned short)(st_mode_of(tst) & 07777)); }
		xpc_dictionary_set_uint64(r, "SECINITD_MESSAGE_TYPE_KEY", 0);
		xpc_dictionary_set_uint64(r, "SECINITD_REPLY_FAILURE_CODE", 0);
	} else if (type == 1) {
		char path[1024], *app;
		int pid = xpc_connection_get_pid(peer);

		if (!fileop_authorize(m, "com.apple.app-sandbox.create-symlink", r)) return;
		if (proc_pidpath(pid, path, sizeof(path)) <= 0) { fileop_fail(r, 22, 1, "Could not determine caller bundle."); return; }
		if ((app = (char *)find(path, ".app/")) != 0) app[4] = 0;		/* the bundle of the caller: up to ".app" */
		if (!fileop_path_ok(src) || (!has_prefix(src, "/usr/local/bin") && !has_prefix(src, "/usr/local/share/man"))) { fileop_fail(r, 22, 2, "Invalid symlink source"); return; }
		if (!fileop_path_ok(tgt) || lstat(tgt, st) != 0 || (st_mode_of(st) & S_IFMT_) != S_IFREG_ || !has_prefix(tgt, path)) { fileop_fail(r, 22, 3, "Invalid symlink target"); return; }
		xpc_dictionary_set_int64(r, "FILEOP_REPLY_OSSTATUS", 0);
		if (symlink(tgt, src) != 0) { fileop_fail(r, *__error(), 3, "Could not create the symbolic link"); return; }
		xpc_dictionary_set_uint64(r, "SECINITD_MESSAGE_TYPE_KEY", 0);
		xpc_dictionary_set_uint64(r, "SECINITD_REPLY_FAILURE_CODE", 0);
	} else {
		out("secinitd: fileoperations: unhandled message type\n");
	}
}

static void
fileop_handle(xpc_object_t peer, xpc_object_t m)
{
	xpc_object_t r;

	if (xpc_get_type(m) != (void *)&_xpc_type_dictionary) return;
	if ((r = xpc_dictionary_create_reply(m)) == 0) return;
	fileop_request(peer, m, r);
	xpc_connection_send_message(peer, r);
	xpc_release(r);
}

static void
handle(xpc_object_t peer, xpc_object_t m, unsigned int myuid)
{
	xpc_object_t r;

	if (xpc_get_type(m) != (void *)&_xpc_type_dictionary) return;
	if ((r = xpc_dictionary_create_reply(m)) == 0) return;
	if (xpc_dictionary_get_uint64(m, "SECINITD_MESSAGE_TYPE_KEY") == 1) {
		register_request(peer, m, r, myuid);
		xpc_connection_send_message(peer, r);
	} else {
		out("secinitd: unhandled message type\n");	/* Apple logs it and sends nothing */
	}
	xpc_release(r);
}

int
main(int argc, char **argv)
{
	unsigned int myuid = geteuid();
	const char *name = "com.apple.secinitd";
	dq q;
	xpc_object_t svc;

	if (argc >= 3 && streq(argv[1], "-check")) {
		struct prog p;
		char c[32];

		prog_get(&p, 0, argv[2]);
		out("path: "); out(p.path); out("\nsigning identifier: "); out(p.ident[0] ? p.ident : "(none)");
		out("\nentitlements: "); out(p.ents ? "parsed" : "none"); out("\nbundle identifier: "); out(p.bundle_id[0] ? p.bundle_id : "(none)");
		out("\napp-sandbox: "); out(ent_true(&p, "com.apple.security.app-sandbox") ? "yes" : "no");
		snprintf(c, sizeof c, "\nqtn flags: %lu\n", qtn_flags(&p)); out(c);
		prog_free(&p);
		return (0);
	}
	int fileops = 0;

	if (argc >= 2 && streq(argv[1], "fileoperations")) { fileops = 1; name = "com.apple.secinitd.fileoperations"; }	/* the system instance (root) */
	if (argc >= 2 && find(argv[1], "name=") == argv[1]) name = argv[1] + 5;
	if (argc >= 3 && find(argv[2], "name=") == argv[2]) name = argv[2] + 5;
	q = dispatch_queue_create("com.apple.secinitd", 0);
	svc = xpc_connection_create_mach_service(name, q, 1 /* XPC_CONNECTION_MACH_SERVICE_LISTENER */);
	xpc_connection_set_event_handler(svc, ^(xpc_object_t peer) {
		if (xpc_get_type(peer) != (void *)&_xpc_type_connection) return;	/* an error of the listener: only connections are taken */
		if (fileops) {
			struct prog pr;
			int ok;

			prog_get(&pr, xpc_connection_get_pid(peer), 0);
			ok = ent_true(&pr, "com.apple.developer.security.privileged-file-operations");
			prog_free(&pr);
			if (!ok) { out("secinitd: fileoperations: caller without com.apple.developer.security.privileged-file-operations\n"); xpc_connection_cancel(peer); return; }
			xpc_connection_set_event_handler(peer, ^(xpc_object_t m) { fileop_handle(peer, m); });
		} else {
			xpc_connection_set_event_handler(peer, ^(xpc_object_t m) { handle(peer, m, myuid); });
		}
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(svc);
	out("secinitd: serving "); out(name); out("\n");
	dispatch_main();
	return (0);
}
