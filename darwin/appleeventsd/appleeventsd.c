/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * appleeventsd for pearOS: the Apple Event session server com.apple.coreservices.appleevents of macOS 26.7.2
 * (/System/Library/CoreServices/appleeventsd --server, job com.apple.coreservices.appleevents).  Its client is AE.framework
 * (CoreServices): raw XPC dictionaries with an int64 "command", sent with a reply.
 *
 * What a process sends when it starts taking Apple Events (aeInitializeFromHIToolbox: the Dock, every AppKit application) and what
 * Apple's daemon answers (captured on the Mac, research/docs/DOCK-SERVICES-2.md 4):
 *   {command 100, appName, signature (int64), needsProcessAssertions (bool), port (the process's Apple Event receive right, send right)}
 *     -> {success true, supressOAPP false, session 0}          (Apple's spelling "supressOAPP")
 *   any other command (or none): the connection is cancelled (the client sees XPC_ERROR_CONNECTION_INVALID / INTERRUPTED)
 * At start it posts the notify(3) name com.apple.coreservices.appleevents.startup (AE.framework reconnects on it), as Apple's does.
 * The check-ins are kept (pid, name, signature, port, bundle identifier, ASN).  Events between processes do not pass through this daemon
 * on the Mac either: AESendMessage asks it for the target's Apple Event port and then sends the Mach message itself.  The lookup is
 * (decompiled from AE.framework, _AppleEventsLookupApplicationPortWithBlock / handleLookupApplicationPortReply, AppleEvents-944):
 *   {command 300, [asn uint64 (high<<32|low)], [appName], [bundleID], [signature uint64], [pid int64], [session int64], options}
 *     -> {success true, result: [ {asn uint64, pid int64, port (send right), bundleID, appName, signature int64, token, needsProcessAssertion bool} ]}
 *   nothing found: {success true, result: []} (AE turns an empty array into a CFError, code -99)
 * The system process (PSN {0,1}, asn 1) is the loginwindow that checked in.
 *
 *   appleeventsd [-v] [name=NAME]      (name=NAME serves another name, for tests on a Mac)
 * Our own code (BSD-2-Clause).
 */
typedef void *xpc_object_t;
typedef void *dq;
typedef unsigned long size_t;

extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern xpc_object_t xpc_connection_create_mach_service(const char *name, dq q, unsigned long flags);
extern void xpc_connection_set_target_queue(xpc_object_t c, dq q);
extern void xpc_connection_resume(xpc_object_t c);
extern void xpc_connection_cancel(xpc_object_t c);
extern void xpc_connection_send_message(xpc_object_t c, xpc_object_t m);
extern int xpc_connection_get_pid(xpc_object_t c);
extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t m);
extern xpc_object_t xpc_dictionary_get_value(xpc_object_t d, const char *k);
extern const char *xpc_dictionary_get_string(xpc_object_t d, const char *k);
extern long long xpc_dictionary_get_int64(xpc_object_t d, const char *k);
extern _Bool xpc_dictionary_get_bool(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_bool(xpc_object_t d, const char *k, _Bool v);
extern void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long long v);
extern xpc_object_t xpc_array_create(xpc_object_t *objs, size_t n);
extern void xpc_array_append_value(xpc_object_t a, xpc_object_t v);
extern xpc_object_t xpc_dictionary_create(const char *const *keys, xpc_object_t *values, size_t n);
extern void xpc_dictionary_set_value(xpc_object_t d, const char *k, xpc_object_t v);
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long long v);
extern unsigned long long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern unsigned int xpc_dictionary_copy_mach_send(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_mach_send(xpc_object_t d, const char *k, unsigned int p);
extern int mach_port_deallocate(unsigned int task, unsigned int name);
extern unsigned int mach_task_self_;
extern int proc_pidpath(int pid, void *buf, unsigned int size);
extern int strcmp(const char *a, const char *b);
extern int strncmp(const char *a, const char *b, size_t n);
extern int strcasecmp(const char *a, const char *b);
extern size_t strlen(const char *s);
extern char *strstr(const char *a, const char *b);
extern char *strdup(const char *s);
extern void *memcpy(void *d, const void *s, size_t n);
/* CoreFoundation: the bundle identifier of the application a process runs */
extern void *CFURLCreateFromFileSystemRepresentation(void *a, const char *b, long n, unsigned char dir);
extern void *CFBundleCreate(void *a, void *url);
extern void *CFBundleGetIdentifier(void *b);
extern unsigned char CFStringGetCString(void *s, char *buf, long n, unsigned int enc);
extern void CFRelease(void *o);
extern xpc_object_t xpc_retain(xpc_object_t o);
extern char *xpc_copy_description(xpc_object_t o);
extern unsigned long long dispatch_time(unsigned long long when, long long delta);
extern void dispatch_after(unsigned long long when, dq q, void (^blk)(void));
extern void xpc_release(xpc_object_t o);
extern void *xpc_get_type(xpc_object_t o);
extern char _xpc_type_dictionary;
extern char _xpc_type_connection;
extern dq dispatch_queue_create(const char *label, void *attr);
extern void dispatch_main(void);
extern int dprintf(int fd, const char *fmt, ...);
extern int notify_post(const char *name);
extern void *malloc(size_t n);
extern void free(void *p);
extern void *dlopen(const char *path, int mode);
extern void *dlsym(void *h, const char *name);
extern int xpc_connection_get_asid(xpc_object_t c);
extern unsigned char CFNumberGetValue(void *number, long type, void *value);

#define XPC_CONNECTION_MACH_SERVICE_LISTENER 1
#define AE_CHECK_IN 100
#define AE_LOOKUP 300
#define AE_LAUNCHED 700		/* the launcher announces a process it started (struct pending) */
#define AE_COPY_ENTITLEMENTS 600
#define SYSTEM_ASN 1ULL		/* PSN {0, kSystemProcess} */

static int verbose;

/* the processes that checked in: the message is kept (it holds the send right of the process's Apple Event port) */
struct client { struct client *next; xpc_object_t conn, checkin; int pid; char *bundle; unsigned long long asn; };
static struct client *clients;

/* a process some launcher started and told us about (command 700) that has not checked in yet.  Seen on pearOS with Apple's AE.framework in `open`:
 *   {command 700, pid (int64), asn (uint64), bundleID, appName, signature (int64), noHintedPort (bool), supressOAPP (bool), options {SupressInitialOAPPEvent: bool}}
 * sent right after the launch and before the application checks in (command 100); the answer here is {success true}.  Apple Events for the process (the launcher sends the
 * 'odoc' next: a lookup, command 300, by asn / pid / bundle identifier) wait until it has checked in, as they must: its Apple Event port exists only then.  supressOAPP is
 * given back in the application's check-in reply, so that an application started to open documents is not also sent the 'oapp' event. */
struct pending { struct pending *next; long long pid; unsigned long long asn; char *bundle; char *name; long long signature; int supress; };
static struct pending *pendings;
struct waiter { struct waiter *next; xpc_object_t conn, req; };
static struct waiter *waiters;
static dq gq;

static void
forget(xpc_object_t c)
{
	struct client **p, *k;

	for (p = &clients; (k = *p) != 0; p = &k->next)
		if (k->conn == c) { *p = k->next; if (k->checkin) xpc_release(k->checkin); xpc_release(k->conn); free(k->bundle); free(k); return; }
}

/* the bundle identifier of the application whose executable is at path (.../X.app/Contents/MacOS/x), strdup'd, or 0 */
static char *
bundle_of(const char *path)
{
	char app[1024], id[256];
	const char *e = strstr(path, ".app/");
	void *url, *b, *s;
	size_t n;

	if (e == 0) return 0;
	n = (size_t)(e - path) + 4;
	if (n >= sizeof app) return 0;
	memcpy(app, path, n); app[n] = 0;
	if ((url = CFURLCreateFromFileSystemRepresentation(0, app, (long)n, 1)) == 0) return 0;
	b = CFBundleCreate(0, url);
	CFRelease(url);
	if (b == 0) return 0;
	s = CFBundleGetIdentifier(b);
	id[0] = 0;
	if (s) CFStringGetCString(s, id, sizeof id, 0x08000100);
	CFRelease(b);
	return id[0] ? strdup(id) : 0;
}

static const char *
tail(const char *p)
{
	const char *s = p, *q;

	for (q = p; *q; q++) if (*q == '/') s = q + 1;
	return s;
}

/* is there a launched process (700) that has not checked in and matches the lookup keys? */
static int
pending_for(xpc_object_t m)
{
	unsigned long long asn = xpc_dictionary_get_value(m, "asn") ? xpc_dictionary_get_uint64(m, "asn") : 0;
	long long pid = xpc_dictionary_get_value(m, "pid") ? xpc_dictionary_get_int64(m, "pid") : 0;
	const char *bid = xpc_dictionary_get_string(m, "bundleID");
	struct pending *q;

	for (q = pendings; q; q = q->next) {
		if (asn && q->asn == asn) return 1;
		if (pid && q->pid == pid) return 1;
		if (!asn && !pid && bid && q->bundle && strcasecmp(bid, q->bundle) == 0) return 1;
	}
	return 0;
}

/* The process Launch Services gave this ASN in the caller's session (0: none).  For a process no launcher announced (700), like the Finder that the
 * session's launchd starts at login: its ASN is not in our list, and a sender names it by that ASN ('psn '), so without this `open -a Finder` answers -600. */
static int
pid_of_asn(int session, unsigned long long asn)
{
	static void *(*create)(void *, unsigned long long);
	static void *(*item)(int, void *, void *);
	static void **key;
	void *h, *a, *n;
	int pid = 0;

	if (create == 0) {
		if ((h = dlopen("/System/Library/Frameworks/CoreServices.framework/CoreServices", 1)) == 0) return 0;
		create = (void *(*)(void *, unsigned long long))dlsym(h, "_LSASNCreateWithUInt64");
		item = (void *(*)(int, void *, void *))dlsym(h, "_LSCopyApplicationInformationItem");
		key = (void **)dlsym(h, "_kLSPIDKey");
	}
	if (create == 0 || item == 0 || key == 0 || (a = create(0, asn)) == 0) return 0;
	if ((n = item(session, a, *key)) != 0) {
		if (!CFNumberGetValue(n, 9 /* kCFNumberIntType */, &pid)) pid = 0;
		CFRelease(n);
	}
	CFRelease(a);
	return pid;
}

/* command 300: the entries of the processes that match every given key */
static xpc_object_t
lookup(xpc_object_t c, xpc_object_t m)
{
	unsigned long long asn = xpc_dictionary_get_value(m, "asn") ? xpc_dictionary_get_uint64(m, "asn") : 0;
	unsigned long long sig = xpc_dictionary_get_value(m, "signature") ? xpc_dictionary_get_uint64(m, "signature") : 0;
	long long pid = xpc_dictionary_get_value(m, "pid") ? xpc_dictionary_get_int64(m, "pid") : 0;
	const char *bid = xpc_dictionary_get_string(m, "bundleID"), *nm = xpc_dictionary_get_string(m, "appName");
	xpc_object_t arr = xpc_array_create(0, 0);
	struct client *k;

	/* an ASN no check-in of ours has: the client it belongs to takes it */
	for (k = clients; asn && k && k->asn != asn; k = k->next) ;
	if (asn && !k) {
		int p = pid_of_asn(xpc_connection_get_asid(c), asn);

		if (verbose) dprintf(2, "appleeventsd: asn 0x%llx is pid %d\n", asn, p);
		for (k = clients; p && k; k = k->next) if (k->pid == p && k->asn == 0) k->asn = asn;
	}
	for (k = clients; k; k = k->next) {
		xpc_object_t in = k->checkin, e;
		const char *cn = xpc_dictionary_get_string(in, "appName");
		long long csig = xpc_dictionary_get_int64(in, "signature");
		unsigned int port;

		if (asn && k->asn != asn) continue;
		if (bid && (k->bundle == 0 || strcasecmp(bid, k->bundle) != 0)) continue;
		if (nm && (cn == 0 || strcasecmp(nm, cn) != 0)) continue;
		if (sig && (unsigned long long)csig != sig) continue;
		if (pid && k->pid != pid) continue;
		if ((port = xpc_dictionary_copy_mach_send(in, "port")) == 0) continue;
		e = xpc_dictionary_create(0, 0, 0);
		xpc_dictionary_set_uint64(e, "asn", k->asn);
		xpc_dictionary_set_int64(e, "pid", k->pid);
		xpc_dictionary_set_mach_send(e, "port", port);
		mach_port_deallocate(mach_task_self_, port);
		if (k->bundle) xpc_dictionary_set_string(e, "bundleID", k->bundle);
		if (cn) xpc_dictionary_set_string(e, "appName", cn);
		xpc_dictionary_set_int64(e, "signature", csig);
		xpc_dictionary_set_bool(e, "needsProcessAssertion", xpc_dictionary_get_bool(in, "needsProcessAssertions"));
		xpc_array_append_value(arr, e);
		xpc_release(e);
	}
	return arr;
}

/* answer a deferred lookup (once: the waiter is unlinked by whoever comes first) */
static void
answer_waiter(struct waiter *w, int timeout)
{
	struct waiter **p;
	xpc_object_t arr, r;

	for (p = &waiters; *p && *p != w; p = &(*p)->next) ;
	if (*p == 0) return;
	*p = w->next;
	arr = lookup(w->conn, w->req);
	if ((r = xpc_dictionary_create_reply(w->req)) != 0) {
		xpc_dictionary_set_bool(r, "success", 1);
		xpc_dictionary_set_value(r, "result", arr);
		xpc_connection_send_message(w->conn, r);
		xpc_release(r);
	}
	if (verbose) dprintf(2, "appleeventsd: deferred lookup answered%s\n", timeout ? " (timeout)" : "");
	xpc_release(arr); xpc_release(w->req); xpc_release(w->conn); free(w);
}

static void
message(xpc_object_t c, xpc_object_t m)
{
	long long cmd = xpc_dictionary_get_value(m, "command") ? xpc_dictionary_get_int64(m, "command") : -1;
	xpc_object_t r;
	int suppress = 0;

	if (cmd == AE_LAUNCHED) {
		struct pending *q = malloc(sizeof *q);
		const char *b = xpc_dictionary_get_string(m, "bundleID"), *n = xpc_dictionary_get_string(m, "appName");

		if (q) {
			q->pid = xpc_dictionary_get_int64(m, "pid"); q->asn = xpc_dictionary_get_uint64(m, "asn");
			q->bundle = b ? strdup(b) : 0; q->name = n ? strdup(n) : 0; q->signature = xpc_dictionary_get_int64(m, "signature");
			q->supress = xpc_dictionary_get_bool(m, "supressOAPP");
			q->next = pendings; pendings = q;
		}
		if (verbose) dprintf(2, "appleeventsd: pid %d announces launched pid %lld asn 0x%llx %s\n", xpc_connection_get_pid(c), q ? q->pid : 0, q ? q->asn : 0, b ? b : "");
		if ((r = xpc_dictionary_create_reply(m)) == 0) return;
		xpc_dictionary_set_bool(r, "success", 1);
		xpc_connection_send_message(c, r);
		xpc_release(r);
		return;
	}
	if (cmd == AE_LOOKUP) {
		xpc_object_t arr;

		if (pending_for(m)) {		/* launched and not checked in yet: answer when it has (or after 20 s) */
			struct waiter *w = malloc(sizeof *w);

			if (w) {
				w->conn = xpc_retain(c); w->req = xpc_retain(m); w->next = waiters; waiters = w;
				if (verbose) dprintf(2, "appleeventsd: pid %d lookup waits for a launched process\n", xpc_connection_get_pid(c));
				dispatch_after(dispatch_time(0, 20000000000LL), gq, ^{ answer_waiter(w, 1); });
				return;
			}
		}
		arr = lookup(c, m);

		if ((r = xpc_dictionary_create_reply(m)) == 0) return;
		xpc_dictionary_set_bool(r, "success", 1);
		xpc_dictionary_set_value(r, "result", arr);
		xpc_release(arr);
		if (verbose) dprintf(2, "appleeventsd: pid %d lookup answered\n", xpc_connection_get_pid(c));
		xpc_connection_send_message(c, r);
		xpc_release(r);
		return;
	}
	if (cmd == AE_COPY_ENTITLEMENTS) {
		/* {command 600, token (the 32 bytes of an audit token), options}: what a receiver asks about the sender of an event
		 * -> {success, insandbox, [entitlements], [designatedRequirements]} (names from AE's reply handler).  Apple's daemon answered an
		 * unentitled process with {success true, insandbox false, token (echoed), uuid}, captured by test/live.sh on a Mac; the
		 * entitlements are not read here yet and the uuid is not known (it is left out). */
		xpc_object_t tok = xpc_dictionary_get_value(m, "token");

		if ((r = xpc_dictionary_create_reply(m)) == 0) return;
		xpc_dictionary_set_bool(r, "success", 1);
		xpc_dictionary_set_bool(r, "insandbox", 0);
		if (tok) xpc_dictionary_set_value(r, "token", tok);
		xpc_connection_send_message(c, r);
		xpc_release(r);
		return;
	}
	if (cmd != AE_CHECK_IN) {
		if (verbose) { char *dsc = xpc_copy_description(m); dprintf(2, "appleeventsd: pid %d command %lld: not served, connection cancelled (Apple's answer): %s\n", xpc_connection_get_pid(c), cmd, dsc ? dsc : ""); if (dsc) free(dsc); }
		xpc_connection_cancel(c);
		return;
	}
	{
		struct client *k = malloc(sizeof *k);
		const char *n = xpc_dictionary_get_string(m, "appName");

		if (k) {
			char path[1024];

			forget(c);
			k->conn = xpc_retain(c); k->checkin = xpc_retain(m); k->pid = xpc_connection_get_pid(c); k->bundle = 0; k->asn = 0;
			if (proc_pidpath(k->pid, path, sizeof path) > 0) {
				k->bundle = bundle_of(path);
				/* the system process is the loginwindow: Apple's, our GNUstep one, or our session agent (loginwindow-session) */
				if (strncmp(tail(path), "loginwindow", 11) == 0 || (k->bundle && strcmp(k->bundle, "com.apple.loginwindow") == 0)) k->asn = SYSTEM_ASN;
			}
			k->next = clients; clients = k;
			{	/* a process a launcher announced (700): it has the ASN given then, and the answer says whether to suppress 'oapp' */
				struct pending **pp, *q;

				for (pp = &pendings; (q = *pp) != 0; pp = &q->next)
					if (q->pid == k->pid) { k->asn = q->asn; suppress = q->supress; *pp = q->next; free(q->bundle); free(q->name); free(q); break; }
			}
		}
		if (verbose) dprintf(2, "appleeventsd: pid %d checks in: %s signature %lld%s\n", xpc_connection_get_pid(c), n ? n : "?",
		    xpc_dictionary_get_int64(m, "signature"), xpc_dictionary_get_bool(m, "needsProcessAssertions") ? " needsProcessAssertions" : "");
	}
	if ((r = xpc_dictionary_create_reply(m)) == 0) return;
	xpc_dictionary_set_bool(r, "success", 1);
	xpc_dictionary_set_bool(r, "supressOAPP", suppress);
	xpc_dictionary_set_int64(r, "session", 0);
	xpc_connection_send_message(c, r);
	xpc_release(r);
	{	/* lookups that waited for this process */
		struct waiter *w, *nx;

		for (w = waiters; w; w = nx) {
			nx = w->next;
			if (!pending_for(w->req)) answer_waiter(w, 0);
		}
	}
}

int
main(int argc, char **argv)
{
	const char *name = "com.apple.coreservices.appleevents";
	dq q = dispatch_queue_create("com.apple.coreservices.appleevents", 0);
	gq = q;
	xpc_object_t l;
	int i;

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (a[0] == '-' && a[1] == 'v') verbose = 1;
		else if (a[0] == 'n' && a[1] == 'a' && a[2] == 'm' && a[3] == 'e' && a[4] == '=') name = a + 5;
	}
	l = xpc_connection_create_mach_service(name, q, XPC_CONNECTION_MACH_SERVICE_LISTENER);
	xpc_connection_set_event_handler(l, ^(xpc_object_t c) {
		if (xpc_get_type(c) != &_xpc_type_connection) return;
		xpc_connection_set_target_queue(c, q);
		xpc_connection_set_event_handler(c, ^(xpc_object_t m) {
			if (xpc_get_type(m) == &_xpc_type_dictionary) message(c, m);
			else forget(c);
		});
		xpc_connection_resume(c);
	});
	xpc_connection_resume(l);
	notify_post("com.apple.coreservices.appleevents.startup");
	if (verbose) dprintf(2, "appleeventsd: serving %s\n", name);
	dispatch_main();
	return 0;
}
