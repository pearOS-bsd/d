/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * pbwire: the same raw pasteboard messages to Apple's pboard logic and to ours, replies printed in a canonical form, so the two can be diffed.
 * No launchd and no Mach name: CoreFoundation of the cache has an in-process pboard (___CFPasteboardStartInProcessServer, an anonymous XPC
 * listener, reached through ___CFPasteboardCreateInProcessPboardEndpointForTest); ours is pbcore.c behind an anonymous listener of this process.
 *   pbwire apple     Apple's server code from the shared cache (the cache disk is needed, as for every Mac program)
 *   pbwire ours      pbcore.c
 * Output: one line per reply field, keys sorted, uuids and pointers replaced by <uuid>, so numbers that differ (generations, change counts, error
 * codes, key sets) are exactly the differences between the two servers.  Built without an SDK: build-wire.sh. */
#include "../pbcore.h"
typedef unsigned long size_t;
typedef void *dq;
extern xpc_object_t xpc_connection_create(const char *, dq);
extern xpc_object_t xpc_connection_create_from_endpoint(xpc_object_t);
extern xpc_object_t xpc_endpoint_create(xpc_object_t);
extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern void xpc_connection_set_target_queue(xpc_object_t c, dq q);
extern void xpc_connection_resume(xpc_object_t c);
extern xpc_object_t xpc_connection_send_message_with_reply_sync(xpc_object_t c, xpc_object_t m);
extern xpc_object_t xpc_retain(xpc_object_t o);
extern void xpc_release(xpc_object_t o);
extern void *xpc_get_type(xpc_object_t o);
extern xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n);
extern _Bool xpc_dictionary_apply(xpc_object_t d, _Bool (^b)(const char *, xpc_object_t));
extern _Bool xpc_array_apply(xpc_object_t a, _Bool (^b)(size_t, xpc_object_t));
extern char *getenv(const char *);
extern char *strchr(const char *, int);
extern int snprintf(char *, size_t, const char *, ...);
extern unsigned long long strtoull(const char *, char **, int);
extern long long strtoll(const char *, char **, int);
extern int atoi(const char *);
extern double atof(const char *);
extern size_t strlen(const char *);
extern void xpc_dictionary_set_double(xpc_object_t d, const char *k, double v);
extern void xpc_dictionary_set_date(xpc_object_t d, const char *k, long long ns);
extern void xpc_dictionary_set_data(xpc_object_t d, const char *k, const void *b, size_t n);
extern double xpc_double_get_value(xpc_object_t);
extern long long xpc_date_get_value(xpc_object_t);
extern char _xpc_type_double, _xpc_type_date;
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long v);
extern void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long v);
extern void xpc_dictionary_set_bool(xpc_object_t d, const char *k, _Bool v);
extern void xpc_dictionary_set_value(xpc_object_t d, const char *k, xpc_object_t v);
extern void xpc_dictionary_set_uuid(xpc_object_t d, const char *k, const unsigned char *u);
extern const unsigned char *xpc_dictionary_get_uuid(xpc_object_t d, const char *k);
extern xpc_object_t xpc_array_create(const xpc_object_t *o, size_t n);
extern void xpc_array_append_value(xpc_object_t a, xpc_object_t v);
extern xpc_object_t xpc_data_create(const void *b, size_t n);
extern long xpc_int64_get_value(xpc_object_t);
extern unsigned long xpc_uint64_get_value(xpc_object_t);
extern _Bool xpc_bool_get_value(xpc_object_t);
extern const char *xpc_string_get_string_ptr(xpc_object_t);
extern size_t xpc_data_get_length(xpc_object_t);
extern const void *xpc_data_get_bytes_ptr(xpc_object_t);
extern dq dispatch_queue_create(const char *label, void *attr);
extern int usleep(unsigned);
extern int fflush(void *);
extern int printf(const char *fmt, ...);
extern int strcmp(const char *, const char *);
extern void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
extern void *malloc(size_t);
extern void arc4random_buf(void *, size_t);
extern char _xpc_type_dictionary, _xpc_type_array, _xpc_type_string, _xpc_type_int64, _xpc_type_uint64, _xpc_type_bool, _xpc_type_data, _xpc_type_uuid, _xpc_type_connection, _xpc_type_error, _xpc_type_double;
extern void __CFPasteboardStartInProcessServer(void);
extern xpc_object_t __CFPasteboardCreateInProcessPboardEndpointForTest(void);

static void dump(const char *path, xpc_object_t o);
typedef struct kv { const char *k; xpc_object_t v; } kv;
static int kvcmp(const void *a, const void *b) { return strcmp(((const kv *)a)->k, ((const kv *)b)->k); }

static void
dump(const char *path, xpc_object_t o)
{
	void *t = xpc_get_type(o);

	if (t == &_xpc_type_dictionary) {
		kv *a = malloc(sizeof(kv) * 64);
		size_t n = 0, i;
		__block size_t *np = &n;

		xpc_dictionary_apply(o, ^_Bool(const char *k, xpc_object_t v) { a[*np].k = k; a[*np].v = v; (*np)++; return 1; });
		qsort(a, n, sizeof(kv), kvcmp);
		printf("%s {%zu}\n", path, n);
		for (i = 0; i < n; i++) {
			char sub[512], *p = sub;
			const char *s = path, *k = a[i].k;

			while (*s && p < sub + 200) *p++ = *s++;
			*p++ = '.';
			while (*k && p < sub + 500) *p++ = *k++;
			*p = 0;
			dump(sub, a[i].v);
		}
	} else if (t == &_xpc_type_array) {
		__block size_t idx = 0;

		printf("%s []\n", path);
		xpc_array_apply(o, ^_Bool(size_t i, xpc_object_t v) { char sub[600]; int k = 0; const char *s = path; (void)idx; while (*s && k < 500) sub[k++] = *s++; sub[k++] = '['; sub[k++] = (char)('0' + (i % 10)); sub[k++] = ']'; sub[k] = 0; dump(sub, v); return 1; });
	} else if (t == &_xpc_type_string) printf("%s string '%s'\n", path, xpc_string_get_string_ptr(o));
	else if (t == &_xpc_type_int64) printf("%s int64 %ld\n", path, xpc_int64_get_value(o));
	else if (t == &_xpc_type_uint64) {
		size_t n = 0; while (path[n]) n++;
		if (n >= 7 && !strcmp(path + n - 7, ".change") && !getenv("PBRAW")) printf("%s uint64 <random change count, 0 = %d>\n", path, xpc_uint64_get_value(o) == 0);	/* random per generation on Apple's: only "is zero" is comparable */
		else printf("%s uint64 %lu\n", path, xpc_uint64_get_value(o));
	}
	else if (t == &_xpc_type_bool) printf("%s bool %d\n", path, xpc_bool_get_value(o));
	else if (t == &_xpc_type_uuid) printf("%s uuid <uuid>\n", path);
	else if (t == &_xpc_type_data) printf("%s data %zu '%.*s'\n", path, xpc_data_get_length(o), (int)(xpc_data_get_length(o) < 64 ? xpc_data_get_length(o) : 64), (const char *)xpc_data_get_bytes_ptr(o));
	else if (t == &_xpc_type_double) printf("%s double %g\n", path, xpc_double_get_value(o));
	else if (t == &_xpc_type_date) printf("%s date %lld\n", path, xpc_date_get_value(o));
	else if (t == &_xpc_type_error) printf("%s ERROR\n", path);
	else printf("%s other type\n", path);
}

#define P "com.apple.pboard."
static xpc_object_t conn, ep_ours;
extern const char *xpc_dictionary_get_string(xpc_object_t, const char *);
static int fulfil_delay = -1;
static unsigned long g_gen, g_chg;
static unsigned char g_pu[16];
extern long long dispatch_time(unsigned long long, long long);
extern void dispatch_after(long long, void *, void (^)(void));
extern void xpc_connection_send_message(xpc_object_t, xpc_object_t);
static unsigned char pbuuid[16];
static const char *NAME = "Apple CFPasteboard general";

static xpc_object_t
req(const char *cmd, const unsigned char *uuid)
{
	xpc_object_t m = xpc_dictionary_create(0, 0, 0);

	xpc_dictionary_set_string(m, P "message", cmd);
	xpc_dictionary_set_string(m, P "pboardName", NAME);
	xpc_dictionary_set_uuid(m, P "uuid", uuid);
	return m;
}
static xpc_object_t
entry(long id, const char *flavor, const char *data, _Bool promise)
{
	xpc_object_t d = xpc_dictionary_create(0, 0, 0);

	xpc_dictionary_set_string(d, "flavorName", flavor);
	xpc_dictionary_set_int64(d, "identifier", id);
	xpc_dictionary_set_uint64(d, "dataflags", 0);
	xpc_dictionary_set_bool(d, "hidden", 0);
	xpc_dictionary_set_bool(d, "promise", promise);
	if (data) { size_t n = 0; xpc_object_t x; while (data[n]) n++; x = xpc_data_create(data, n); xpc_dictionary_set_value(d, "data", x); xpc_release(x); }
	return d;
}
static void
step(const char *title, xpc_object_t m)
{
	xpc_object_t r = xpc_connection_send_message_with_reply_sync(conn, m);

	usleep(150000);		/* let the daemon's pushes of this step arrive and print before the title: output order is then the same for both servers */
	printf("== %s\n", title);
	dump("reply", r);
	if (title[0] == 'c' && title[1] == 'r') { const unsigned char *u = xpc_dictionary_get_uuid(r, P "uuid"); if (u) { int i; for (i = 0; i < 16; i++) pbuuid[i] = u[i]; } }
	xpc_release(r);
	xpc_release(m);
	fflush(0);
}

static dq pbwire_queue;
void
pb_ask_peer(xpc_object_t conn, xpc_object_t msg, void (*done)(void *, xpc_object_t), void *ctx)
{
	extern void xpc_connection_send_message_with_reply(xpc_object_t, xpc_object_t, dq, void (^)(xpc_object_t));
	xpc_connection_send_message_with_reply(conn, msg, pbwire_queue, ^(xpc_object_t r) { done(ctx, r); });
}

int
main(int argc, char **argv)
{
	dq q = dispatch_queue_create("pbwire", 0);
	pbwire_queue = q;
	unsigned char cid[16];
	xpc_object_t m, a, e;
	int ours = argc > 1 && argv[1][0] == 'o';

	if (ours) {
		xpc_object_t l = xpc_connection_create(0, q);
		ep_ours = xpc_endpoint_create(l);

		xpc_connection_set_event_handler(l, ^(xpc_object_t c) {
			if (xpc_get_type(c) != &_xpc_type_connection) return;
			xpc_retain(c);
			pb_client_new(c);
			xpc_connection_set_target_queue(c, q);
			xpc_connection_set_event_handler(c, ^(xpc_object_t mm) { if (xpc_get_type(mm) == &_xpc_type_dictionary) pb_client_message(c, mm); else pb_client_gone(c); });
			xpc_connection_resume(c);
		});
		xpc_connection_resume(l);
		conn = xpc_connection_create_from_endpoint(ep_ours);
	} else {
		__CFPasteboardStartInProcessServer();
		conn = xpc_connection_create_from_endpoint(__CFPasteboardCreateInProcessPboardEndpointForTest());
	}
	xpc_connection_set_event_handler(conn, ^(xpc_object_t mm) {
		if (xpc_get_type(mm) != &_xpc_type_dictionary) return;
		dump("push", mm);
		/* scenario 3 with a delay (pbwire SERVER 3 MS): the owner answers fulfill-promise MS milliseconds later by registering the data */
		if (fulfil_delay >= 0 && !strcmp(xpc_dictionary_get_string(mm, P "message") ?: "", P "fulfill-promise")) {
			dispatch_after(dispatch_time(0, (long long)fulfil_delay * 1000000LL), q, ^{
				xpc_object_t m2 = req(P "register-entries", pbuuid), a2 = xpc_array_create(0, 0), e2 = entry(1, "com.pearos.test.lazy", "fulfilled", 1);

				/* what a real owner (NSPasteboard's data provider) registers: the promise uuid, promise true, the data and dataflags 0x20000000 */
				xpc_dictionary_set_uint64(e2, "dataflags", 536870912);
				xpc_dictionary_set_uuid(e2, "uuid", g_pu);

				xpc_dictionary_set_uint64(m2, P "generation", g_gen); xpc_dictionary_set_uint64(m2, P "change", g_chg);
				xpc_array_append_value(a2, e2); xpc_release(e2); xpc_dictionary_set_value(m2, P "entry-array", a2); xpc_release(a2);
				xpc_connection_send_message(conn, m2);
				printf("== (A registered the data %d ms after the push)\n", fulfil_delay); fflush(0);
			});
		}
	});
	xpc_connection_resume(conn);
	printf("server %s\n", ours ? "ours" : "apple");
	if (argc > 2 && argv[2][0] == '3') {	/* pbwire SERVER 3: a promise (entry without data): what the owner is sent when another client asks for the data, and when it answers */
		xpc_object_t connB = xpc_connection_create_from_endpoint(ours ? ep_ours : __CFPasteboardCreateInProcessPboardEndpointForTest());
		unsigned char ub[16];
		xpc_object_t r1;
		unsigned long gen, chg;
		extern unsigned long xpc_dictionary_get_uint64(xpc_object_t, const char *);
		extern void xpc_connection_send_message_with_reply(xpc_object_t, xpc_object_t, dq, void (^)(xpc_object_t));

		xpc_connection_set_event_handler(connB, ^(xpc_object_t mm) { if (xpc_get_type(mm) == &_xpc_type_dictionary) dump("pushB", mm); });
		xpc_connection_resume(connB);
		arc4random_buf(cid, 16);
		step("A create", req(P "create", cid));
		step("A begin-generation", req(P "begin-generation", pbuuid));
		m = req(P "create", cid); r1 = xpc_connection_send_message_with_reply_sync(connB, m); usleep(150000);
		{ const unsigned char *u = xpc_dictionary_get_uuid(r1, P "uuid"); if (u) { int i; for (i = 0; i < 16; i++) ub[i] = u[i]; } }
		m = req(P "get-counts", pbuuid); r1 = xpc_connection_send_message_with_reply_sync(conn, m); gen = xpc_dictionary_get_uint64(r1, P "generation"); chg = xpc_dictionary_get_uint64(r1, P "change");
		g_gen = gen; g_chg = chg; if (argc > 3) fulfil_delay = atoi(argv[3]);
		m = req(P "register-entries", pbuuid); xpc_dictionary_set_uint64(m, P "generation", gen); xpc_dictionary_set_uint64(m, P "change", chg);
		a = xpc_array_create(0, 0); e = entry(1, "com.pearos.test.lazy", 0, 1);
		arc4random_buf(g_pu, 16); xpc_dictionary_set_uuid(e, "uuid", g_pu);
		xpc_array_append_value(a, e); xpc_release(e);
		e = entry(1, "public.utf8-plain-text", "plain", 0); xpc_array_append_value(a, e); xpc_release(e);
		xpc_dictionary_set_value(m, P "entry-array", a); xpc_release(a); step("A register-entries (one promise, one with data)", m);
		m = req(P "refresh-cache", ub); xpc_dictionary_set_uint64(m, P "change", 0); xpc_dictionary_set_bool(m, P "includeAvailableData", 1);
		r1 = xpc_connection_send_message_with_reply_sync(connB, m); usleep(150000); printf("== B refresh-cache\n"); dump("reply", r1);
		m = req(P "request-data", ub); xpc_dictionary_set_uint64(m, P "generation", gen);
		e = entry(1, "com.pearos.test.lazy", 0, 0); xpc_dictionary_set_value(m, P "entry", e); xpc_release(e);
		xpc_connection_send_message_with_reply(connB, m, q, ^(xpc_object_t rr) { printf("== B request-data reply (late)\n"); dump("reply", rr); fflush(0); });
		{ int w; for (w = 0; w < 14; w++) { usleep(500000); if (w == 1 || w == 5 || w == 13) { printf("== (%.1f s)\n", (w + 1) * 0.5); fflush(0); } } }
		if (fulfil_delay >= 0) { usleep(300000); return 0; }
		/* A answers the way a client does: register the data (same generation) */
		m = req(P "register-entries", pbuuid); xpc_dictionary_set_uint64(m, P "generation", gen); xpc_dictionary_set_uint64(m, P "change", chg);
		a = xpc_array_create(0, 0); e = entry(1, "com.pearos.test.lazy", "fulfilled", 0); xpc_array_append_value(a, e); xpc_release(e);
		xpc_dictionary_set_value(m, P "entry-array", a); xpc_release(a); step("A register-entries (the promised data)", m);
		usleep(500000); printf("== (end)\n");
		return 0;
	}
	if (argc > 2 && argv[2][0] == '2') {	/* pbwire SERVER 2: two clients, a lazy owner (has-entries), a waiting reader */
		xpc_object_t connB = xpc_connection_create_from_endpoint(ours ? ep_ours : __CFPasteboardCreateInProcessPboardEndpointForTest());
		unsigned char ub[16];
		xpc_object_t r1;
		unsigned long gen, chg;
		extern unsigned long xpc_dictionary_get_uint64(xpc_object_t, const char *);
		extern void xpc_connection_send_message_with_reply(xpc_object_t, xpc_object_t, dq, void (^)(xpc_object_t));

		xpc_connection_set_event_handler(connB, ^(xpc_object_t mm) { if (xpc_get_type(mm) == &_xpc_type_dictionary) dump("pushB", mm); });
		xpc_connection_resume(connB);
		arc4random_buf(cid, 16);
		step("A create", req(P "create", cid));
		m = req(P "begin-generation", pbuuid); step("A begin-generation", m);
		/* B asks as the second client of the same store */
		m = req(P "create", cid);
		r1 = xpc_connection_send_message_with_reply_sync(connB, m); usleep(150000);
		printf("== B create\n"); dump("reply", r1); { const unsigned char *u = xpc_dictionary_get_uuid(r1, P "uuid"); if (u) { int i; for (i = 0; i < 16; i++) ub[i] = u[i]; } }
		m = req(P "get-counts", ub); r1 = xpc_connection_send_message_with_reply_sync(connB, m); usleep(150000); printf("== B get-counts\n"); dump("reply", r1);
		gen = xpc_dictionary_get_uint64(r1, P "generation"); chg = xpc_dictionary_get_uint64(r1, P "change");
		/* A says it will have entries, B asks for them: does B wait, does A get a flush-entries push? */
		m = req(P "has-entries", pbuuid); xpc_dictionary_set_uint64(m, P "generation", gen);
		xpc_connection_send_message(conn, m); usleep(150000); printf("== A has-entries (sent)\n");
		m = req(P "refresh-cache", ub); xpc_dictionary_set_uint64(m, P "change", 0); xpc_dictionary_set_bool(m, P "includeAvailableData", 1);
		xpc_connection_send_message_with_reply(connB, m, q, ^(xpc_object_t rr) { printf("== B refresh-cache reply (late)\n"); dump("reply", rr); fflush(0); });
		usleep(700000); printf("== (B waited 0.7 s)\n"); fflush(0);
		m = req(P "register-entries", pbuuid); xpc_dictionary_set_uint64(m, P "generation", gen); xpc_dictionary_set_uint64(m, P "change", chg);
		a = xpc_array_create(0, 0); e = entry(1, "public.utf8-plain-text", "lazy", 0); xpc_array_append_value(a, e); xpc_release(e);
		xpc_dictionary_set_value(m, P "entry-array", a); xpc_release(a); step("A register-entries", m);
		usleep(500000); printf("== (end)\n");
		/* a third create after the generation exists */
		m = req(P "create", cid); r1 = xpc_connection_send_message_with_reply_sync(connB, m); usleep(150000); printf("== B create again\n"); dump("reply", r1);
		return 0;
	}

	arc4random_buf(cid, 16);
	step("create", req(P "create", cid));
	step("get-counts", req(P "get-counts", pbuuid));
	step("begin-generation", req(P "begin-generation", pbuuid));
	step("get-counts after begin", req(P "get-counts", pbuuid));
	/* the generation to use is the one the store reports now */
	{
		xpc_object_t c = req(P "get-counts", pbuuid), r = xpc_connection_send_message_with_reply_sync(conn, c);
		extern unsigned long xpc_dictionary_get_uint64(xpc_object_t, const char *);
		unsigned long gen = xpc_dictionary_get_uint64(r, P "generation"), chg = xpc_dictionary_get_uint64(r, P "change");

		xpc_release(r); xpc_release(c);
		m = req(P "register-entries", pbuuid);
		xpc_dictionary_set_uint64(m, P "generation", gen);
		xpc_dictionary_set_uint64(m, P "change", chg);
		a = xpc_array_create(0, 0);
		e = entry(1, "public.utf8-plain-text", "hello", 0); xpc_array_append_value(a, e); xpc_release(e);
		e = entry(1, "com.apple.traditional-mac-plain-text", "hello", 0); xpc_array_append_value(a, e); xpc_release(e);
		xpc_dictionary_set_value(m, P "entry-array", a); xpc_release(a);
		step("register-entries", m);
		if (argc > 2) {	/* pbwire SERVER COMMAND [KEY=TYPE:VALUE ...] [then COMMAND ...]: commands after the setup, in a process of its own (some commands make Apple's server drop the connection).
				 * KEY is without the prefix com.apple.pboard.  TYPE: u uint64, i int64, b bool, s string, f double, d xpc date (ns since 2001), x data,
				 * e entry (VALUE = flavor or flavor@dataflags, identifier 1), g the store's generation (VALUE ignored) */
			int ai = 2;
			while (ai < argc) {
				char c[96]; int k = 0, j;
				for (j = 0; P[j]; j++) c[k++] = P[j];
				for (j = 0; argv[ai][j]; j++) c[k++] = argv[ai][j];
				c[k] = 0;
				m = req(c, pbuuid);
				const char *name = argv[ai++];
				for (; ai < argc && strcmp(argv[ai], "then"); ai++) {
					char key[96], *eq = strchr(argv[ai], '='), *v, *at;
					if (!eq || eq[2] != ':') continue;
					v = eq + 3;
					snprintf(key, sizeof key, P "%.*s", (int)(eq - argv[ai]), argv[ai]);
					switch (eq[1]) {
					case 'u': xpc_dictionary_set_uint64(m, key, strtoull(v, 0, 0)); break;
					case 'g': xpc_dictionary_set_uint64(m, key, gen); break;
					case 'i': xpc_dictionary_set_int64(m, key, strtoll(v, 0, 0)); break;
					case 'b': xpc_dictionary_set_bool(m, key, atoi(v)); break;
					case 's': xpc_dictionary_set_string(m, key, v); break;
					case 'f': xpc_dictionary_set_double(m, key, atof(v)); break;
					case 'd': xpc_dictionary_set_date(m, key, strtoll(v, 0, 0)); break;
					case 'x': xpc_dictionary_set_data(m, key, v, strlen(v)); break;
					case 'e': {
						char fl[96]; at = strchr(v, '@'); snprintf(fl, sizeof fl, "%.*s", at ? (int)(at - v) : (int)strlen(v), v);
						e = entry(1, fl, 0, 0);
						if (at) xpc_dictionary_set_uint64(e, P "dataflags", strtoull(at + 1, 0, 0));
						xpc_dictionary_set_value(m, key, e); xpc_release(e); break; }
					}
				}
				step(name, m);
				if (ai < argc) ai++;	/* "then" */
			}
			return 0;
		}
		step("get-counts after register", req(P "get-counts", pbuuid));
		m = req(P "refresh-cache", pbuuid); xpc_dictionary_set_uint64(m, P "change", 0); xpc_dictionary_set_bool(m, P "includeAvailableData", 0); step("refresh-cache metadata", m);
		m = req(P "refresh-cache", pbuuid); xpc_dictionary_set_uint64(m, P "change", 0); xpc_dictionary_set_bool(m, P "includeAvailableData", 1); step("refresh-cache with data", m);
		m = req(P "request-data", pbuuid); xpc_dictionary_set_uint64(m, P "generation", gen);
		e = entry(1, "public.utf8-plain-text", 0, 0); xpc_dictionary_set_value(m, P "entry", e); xpc_release(e); step("request-data", m);
		m = req(P "request-data", pbuuid); xpc_dictionary_set_uint64(m, P "generation", gen);
		e = entry(1, "no.such.flavor", 0, 0); xpc_dictionary_set_value(m, P "entry", e); xpc_release(e); step("request-data missing flavor", m);
		m = req(P "request-data", pbuuid); xpc_dictionary_set_uint64(m, P "generation", gen + 7);
		e = entry(1, "public.utf8-plain-text", 0, 0); xpc_dictionary_set_value(m, P "entry", e); xpc_release(e); step("request-data wrong generation", m);
		m = req(P "register-entries", pbuuid); xpc_dictionary_set_uint64(m, P "generation", gen - 1); xpc_dictionary_set_uint64(m, P "change", chg);
		a = xpc_array_create(0, 0); e = entry(9, "x.stale", "y", 0); xpc_array_append_value(a, e); xpc_release(e);
		xpc_dictionary_set_value(m, P "entry-array", a); xpc_release(a); step("register-entries stale generation", m);
		step("barrier", req(P "barrier", pbuuid));
		step("set-data-flags", req(P "set-data-flags", pbuuid));
		step("begin-generation again", req(P "begin-generation", pbuuid));
		m = req(P "refresh-cache", pbuuid); xpc_dictionary_set_uint64(m, P "change", 0); step("refresh-cache after new generation", m);
	}
	return 0;
}
