/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * dntest: a client of distnoted written against libxpc only (no CoreFoundation): it connects to the system instance, registers for one
 * notification, posts it and waits for the "post_token" that distnoted must send back; then it unregisters, posts again and checks that
 * nothing comes.  The messages are the ones CFNotificationCenterGetDistributedCenter sends (see ../distnoted.c).
 *   dntest [service]       default service com.apple.distributed_notifications@1v3 (the system instance; a user's is ...@Uv3); exit 0 = every step passed
 * The lines that start with TIME: are timing, the others must be identical against Apple's distnoted and ours (test/mac.sh runs both on a Mac).
 * Built like distnoted (build.sh builds it too); runs on the Mach-O side of pearOS and, for the differential test, on a Mac.
 */
typedef void *xpc_object_t;
typedef void *dq;
typedef unsigned long size_t;

extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern xpc_object_t xpc_connection_create_mach_service(const char *name, dq q, unsigned long flags);
extern void xpc_connection_resume(xpc_object_t c);
extern void xpc_connection_send_message(xpc_object_t c, xpc_object_t m);
extern xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n);
extern const char *xpc_dictionary_get_string(xpc_object_t d, const char *k);
extern unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long v);
extern xpc_object_t xpc_array_create(const xpc_object_t *o, size_t n);
extern void xpc_array_append_value(xpc_object_t a, xpc_object_t v);
extern xpc_object_t xpc_uint64_create(unsigned long v);
extern void xpc_dictionary_set_value(xpc_object_t d, const char *k, xpc_object_t v);
extern void xpc_release(xpc_object_t o);
extern void *xpc_get_type(xpc_object_t o);
extern const struct _xpc_type_s _xpc_type_dictionary;
extern dq dispatch_queue_create(const char *label, void *attr);
extern void dispatch_main(void);
extern unsigned long long dispatch_time(unsigned long long when, long long delta);
extern void dispatch_after_f(unsigned long long when, dq queue, void *ctx, void (*work)(void *));
extern int write(int, const void *, size_t);
extern void _exit(int);
extern unsigned long strlen(const char *);
extern int gettimeofday(void *tv, void *tz);
struct tv { long sec; int usec; };
static long now_ms(void) { struct tv t; gettimeofday(&t, 0); return t.sec * 1000 + t.usec / 1000; }
static long t_start;
static void out_s(const char *s) { write(1, s, strlen(s)); }
static void outn(long v) { char b[24]; int i = 23; b[i] = 0; if (v == 0) b[--i] = '0'; while (v > 0) { b[--i] = '0' + v % 10; v /= 10; } out_s(b + i); }

static dq q;
static xpc_object_t conn;
static int step;			/* 1: registered and posted, waiting for the delivery; 2: unregistered, posted again, waiting for silence */
static const char *NAME = "com.pearos.test.dntest", *OBJ = "pear-object";

static void out(const char *s) { out_s(s); }
static void fail(const char *why) { out("FAIL: "); out(why); out("\n"); _exit(1); }

static void send_dict(const char *method, const char *name, const char *obj, unsigned long token, unsigned long options)
{
	xpc_object_t m = xpc_dictionary_create(0, 0, 0);
	xpc_dictionary_set_uint64(m, "version", 1);
	xpc_dictionary_set_string(m, "method", method);
	if (name) xpc_dictionary_set_string(m, "name", name);
	if (obj) xpc_dictionary_set_string(m, "object", obj);
	if (token) xpc_dictionary_set_uint64(m, "token", token);
	xpc_dictionary_set_uint64(m, "options", options);
	xpc_connection_send_message(conn, m);
	xpc_release(m);
}

static void quiet_done(void *x) { (void)x; if (step == 2) { out("PASS: no delivery after unregister\nALL PASSED\n"); _exit(0); } }
static void timeout(void *x) { (void)x; fail(step == 1 ? "no post_token within 5 s" : "timeout"); }

int main(int argc, char **argv)
{
	const char *svc = argc > 1 ? argv[1] : "com.apple.distributed_notifications@1v3";

	q = dispatch_queue_create("dntest", 0);
	conn = xpc_connection_create_mach_service(svc, q, 0);
	if (conn == 0) fail("xpc_connection_create_mach_service returned NULL");
	xpc_connection_set_event_handler(conn, ^(xpc_object_t m) {
		if (xpc_get_type(m) != (void *)&_xpc_type_dictionary) fail("connection error (invalid or interrupted)");
		if (xpc_dictionary_get_uint64(m, "version") != 1 || xpc_dictionary_get_string(m, "method") == 0) return;
		{
			const char *mt = xpc_dictionary_get_string(m, "method"), *n = xpc_dictionary_get_string(m, "name"), *o = xpc_dictionary_get_string(m, "object");
			int ok = mt[0] == 'p' && mt[4] == '_' && n && o && xpc_dictionary_get_uint64(m, "token") == 7;
			unsigned i;
			for (i = 0; ok && NAME[i]; i++) if (n[i] != NAME[i]) ok = 0;
			for (i = 0; ok && OBJ[i]; i++) if (o[i] != OBJ[i]) ok = 0;
			if (step == 1 && ok) {
				out("PASS: post_token with the right token, name and object\nTIME: ");
				outn(now_ms() - t_start); out(" ms from the first message to the delivery (the first client makes launchd start the daemon); not part of a comparison\n");
				step = 2;
				{
					xpc_object_t u = xpc_dictionary_create(0, 0, 0), t = xpc_array_create(0, 0);
					xpc_array_append_value(t, xpc_uint64_create(7));
					xpc_dictionary_set_uint64(u, "version", 1);
					xpc_dictionary_set_string(u, "method", "unregister");
					xpc_dictionary_set_value(u, "tokens", t);
					xpc_connection_send_message(conn, u);
					xpc_release(t); xpc_release(u);
				}
				send_dict("post", NAME, OBJ, 0, 1);
				dispatch_after_f(dispatch_time(0, 1000000000LL), q, 0, quiet_done);
			} else if (step == 2 && ok) fail("a notification was delivered after unregister");
		}
	});
	xpc_connection_resume(conn);
	step = 1; t_start = now_ms();
	send_dict("register", NAME, OBJ, 7, 1);
	send_dict("post", NAME, OBJ, 0, 1);
	dispatch_after_f(dispatch_time(0, 5000000000LL), q, 0, timeout);
	dispatch_main();
	return 0;
}
