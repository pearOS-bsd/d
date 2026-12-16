/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * rbtest: a client of runningboardd written against libxpc only (no RunningBoardServices): it sends the dictionaries that RBSConnection sends
 * ({rbs_selector, rbs_argument_N}) over an xpc connection to com.apple.runningboard and prints the fields of each reply that do not depend on
 * the machine: the class names of the handshake answer and of the handle in it, whether the handle names this process, the type of the
 * answer to saveEndowment, to a "void_" selector, and what the client gets for a selector that is not served.
 *   rbtest [service [v]]  v: also print the description of every reply (pointers differ, not for diffs); default com.apple.runningboard; exit 0 = every reply had the expected shape
 */
typedef void *xpc_object_t;
typedef unsigned long size_t;

extern xpc_object_t xpc_connection_create_mach_service(const char *name, void *q, unsigned long flags);
extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern void xpc_connection_resume(xpc_object_t c);
extern xpc_object_t xpc_connection_send_message_with_reply_sync(xpc_object_t c, xpc_object_t m);
extern xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n);
extern const char *xpc_dictionary_get_string(xpc_object_t d, const char *k);
extern long xpc_dictionary_get_int64(xpc_object_t d, const char *k);
extern xpc_object_t xpc_dictionary_get_value(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long v);
extern void xpc_dictionary_set_value(xpc_object_t d, const char *k, xpc_object_t v);
extern _Bool xpc_bool_get_value(xpc_object_t b);
extern unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern char *xpc_copy_description(xpc_object_t o);
extern void free(void *);
extern const void *xpc_dictionary_get_data(xpc_object_t d, const char *k, size_t *len);
extern int open(const char *, int, ...);
extern int close(int);
extern void *xpc_get_type(xpc_object_t o);
extern void xpc_release(xpc_object_t o);
extern int getpid(void);
extern int write(int, const void *, size_t);
extern unsigned long strlen(const char *);
extern char _xpc_type_dictionary, _xpc_type_error, _xpc_type_bool, _xpc_type_array;

static int bad, verbose;
static void out(const char *s) { write(1, s, strlen(s)); }
static void outn(long v)
{
	char b[24]; int i = 23; unsigned long u = v < 0 ? -v : v;
	b[i] = 0; do { b[--i] = '0' + u % 10; u /= 10; } while (u);
	if (v < 0) b[--i] = '-';
	out(b + i);
}
static const char *kind(xpc_object_t r)
{
	void *t;
	if (!r) return "none";
	t = xpc_get_type(r);
	return t == &_xpc_type_dictionary ? "dictionary" : t == &_xpc_type_error ? "error" : t == &_xpc_type_bool ? "bool" : t == &_xpc_type_array ? "array" : "other";
}
static const char *s(const char *p) { return p ? p : "(none)"; }
static int isdict(xpc_object_t r) { return r && xpc_get_type(r) == &_xpc_type_dictionary; }

/* verbose: the reply's keyed archive (an error of the daemon) goes to a file named after the selector, for plutil -p */
static void dump(const char *sel, xpc_object_t r)
{
	char name[96]; size_t n = 0, i = 0, len = 0; const void *d; int fd;
	if (!verbose || !isdict(r) || !(d = xpc_dictionary_get_data(r, "bsx_archive", &len))) return;
	for (; sel[i] && i < 80; i++) name[i] = sel[i] == ':' ? '_' : sel[i];
	name[i++] = '.'; name[i++] = 'b'; name[i++] = 'p'; name[i++] = 'l'; name[i] = 0; (void)n;
	if ((fd = open(name, 0x601, 0644)) >= 0) { write(fd, d, len); close(fd); }
}

static xpc_object_t ask(xpc_object_t c, const char *sel)
{
	xpc_object_t m = xpc_dictionary_create(0, 0, 0), r;
	xpc_dictionary_set_string(m, "rbs_selector", sel);
	r = xpc_connection_send_message_with_reply_sync(c, m);
	xpc_release(m);
	out(sel); out(": reply "); out(kind(r));
	if (verbose && r) { char *d = xpc_copy_description(r); out("\n"); if (d) { out(d); free(d); } out("\n"); }
	dump(sel, r);
	return r;
}

int main(int argc, char **argv)
{
	xpc_object_t c = xpc_connection_create_mach_service(argc > 1 ? argv[1] : "com.apple.runningboard", 0, 0), r, rv, h, ch, id, m, pr, pid;
	long me = getpid();

	verbose = argc > 2;
	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(c);

	r = ask(c, "handshakeWithRequest:");
	rv = isdict(r) ? xpc_dictionary_get_value(r, "return-value") : 0;
	if (rv) {
		h = xpc_dictionary_get_value(rv, "_handle"); ch = h ? xpc_dictionary_get_value(h, "_codedHandle") : 0; id = ch ? xpc_dictionary_get_value(ch, "_identity") : 0;
		out(" response="); out(s(xpc_dictionary_get_string(rv, "bsx_class")));
		out(" success-keys="); out(kind(xpc_dictionary_get_value(rv, "success-keys")));
		out(" fail-keys="); out(kind(xpc_dictionary_get_value(rv, "fail-keys")));
		out(" handle="); out(h ? s(xpc_dictionary_get_string(h, "bsx_class")) : "(none)");
		out(" identity="); out(id ? s(xpc_dictionary_get_string(id, "bsx_class")) : "(none)");
		out(" handle-pid-is-mine="); outn(ch && (long)xpc_dictionary_get_uint64(ch, "_pid") == me);
		out(" bundle="); out(ch && xpc_dictionary_get_value(ch, "_bundle") ? s(xpc_dictionary_get_string(xpc_dictionary_get_value(ch, "_bundle"), "bsx_class")) : "(none)");
	} else bad = 1;
	out("\n");

	r = ask(c, "saveEndowment:withError:");
	rv = isdict(r) ? xpc_dictionary_get_value(r, "return-value") : 0;
	out(" return-value="); out(kind(rv)); if (rv && xpc_get_type(rv) == &_xpc_type_bool) { out(" "); outn(xpc_bool_get_value(rv)); }
	out("\n");

	r = ask(c, "void_noteSomething:");
	out(" return-value="); out(isdict(r) ? kind(xpc_dictionary_get_value(r, "return-value")) : "n/a");
	out("\n");

	/* lookupHandleForPredicate:error: for this process, as -[RBSConnection] sends it */
	m = xpc_dictionary_create(0, 0, 0); pr = xpc_dictionary_create(0, 0, 0); pid = xpc_dictionary_create(0, 0, 0);
	xpc_dictionary_set_string(m, "rbs_selector", "lookupHandleForPredicate:error:");
	xpc_dictionary_set_int64(pid, "_pid", me);
	xpc_dictionary_set_value(pr, "_identifier", pid);
	xpc_dictionary_set_string(pr, "bsx_class", "RBSProcessIdentifierPredicate");
	{ xpc_object_t a0 = xpc_dictionary_create(0, 0, 0); xpc_dictionary_set_value(a0, "_predicate", pr); xpc_dictionary_set_string(a0, "bsx_class", "RBSProcessPredicate"); xpc_dictionary_set_value(m, "rbs_argument_0", a0); }
	r = xpc_connection_send_message_with_reply_sync(c, m);
	out("lookupHandleForPredicate:error: reply "); out(kind(r));
	if (verbose && r) { char *d = xpc_copy_description(r); out("\n"); if (d) { out(d); free(d); } out("\n"); }
	rv = isdict(r) ? xpc_dictionary_get_value(r, "return-value") : 0;
	if (rv) {
		ch = xpc_dictionary_get_value(rv, "_codedHandle");
		out(" handle="); out(s(xpc_dictionary_get_string(rv, "bsx_class")));
		out(" handle-pid-is-mine="); outn(ch && (long)xpc_dictionary_get_uint64(ch, "_pid") == me);
	} else out(" no handle");
	out("\n");

	r = ask(c, "no_such_selector:");
	if (r && xpc_get_type(r) == &_xpc_type_error) { out(" "); out(s(xpc_dictionary_get_string(r, "XPCErrorDescription"))); }
	else if (isdict(r)) {	/* the Mac's daemon answers an error object: a keyed archive and where in it the error is */
		size_t n = 0;
		out(" archive="); out(xpc_dictionary_get_data(r, "bsx_archive", &n) ? "yes" : "no");
		out(" error-index="); out(xpc_dictionary_get_value(r, "__RBSXPCError__") && xpc_dictionary_get_string(xpc_dictionary_get_value(r, "__RBSXPCError__"), "bsx_index") ? "yes" : "no");
	}
	out("\n");
	return bad;
}
