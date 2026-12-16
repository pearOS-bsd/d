/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * lsdtest: a client of the LaunchServices daemon written against libxpc only (no LaunchServices.framework): it sends the commands that LaunchServices
 * sends (research/docs/LAUNCHSERVICES-WIRE.md) to com.apple.coreservices.launchservicesd and prints the fields of each reply with their wire types.
 *   lsdtest [service]   exit 0 = every command got a dictionary with the fields the Mac's launchservicesd gives
 */
typedef void *xpc_object_t;
typedef unsigned long size_t;

extern xpc_object_t xpc_connection_create_mach_service(const char *name, void *q, unsigned long flags);
extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern void xpc_connection_resume(xpc_object_t c);
extern xpc_object_t xpc_connection_send_message_with_reply_sync(xpc_object_t c, xpc_object_t m);
extern xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n);
extern xpc_object_t xpc_dictionary_get_value(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long v);
extern void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long v);
extern _Bool xpc_dictionary_get_bool(xpc_object_t d, const char *k);
extern long xpc_dictionary_get_int64(xpc_object_t d, const char *k);
extern unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern unsigned long xpc_dictionary_get_count(xpc_object_t d);
extern void *xpc_get_type(xpc_object_t o);
extern void xpc_release(xpc_object_t o);
extern int write(int, const void *, size_t);
extern unsigned long strlen(const char *);
extern char _xpc_type_dictionary, _xpc_type_shmem, _xpc_type_int64, _xpc_type_uint64;

static int bad;
static void out(const char *s) { write(1, s, strlen(s)); }
static void outn(long v)
{
	char b[24]; int i = 23; unsigned long u = v < 0 ? -v : v;
	b[i] = 0; do { b[--i] = '0' + u % 10; u /= 10; } while (u);
	if (v < 0) b[--i] = '-';
	out(b + i);
}

/* command, and the "clientversion" the check-in carries */
static xpc_object_t ask(xpc_object_t c, const char *label, long cmd, long cv)
{
	xpc_object_t m = xpc_dictionary_create(0, 0, 0), r;
	xpc_dictionary_set_int64(m, "command", cmd);
	if (cv) xpc_dictionary_set_uint64(m, "clientversion", cv);
	xpc_dictionary_set_int64(m, "session", 100000);
	r = xpc_connection_send_message_with_reply_sync(c, m);
	xpc_release(m);
	out(label); out(":");
	if (!r || xpc_get_type(r) != &_xpc_type_dictionary) { out(" reply not-a-dictionary\n"); bad = 1; return 0; }
	out(" keys="); outn(xpc_dictionary_get_count(r));
	out(" success="); outn(xpc_dictionary_get_bool(r, "success"));
	return r;
}

int main(int argc, char **argv)
{
	xpc_object_t c = xpc_connection_create_mach_service(argc > 1 ? argv[1] : "com.apple.coreservices.launchservicesd", 0, 0), r;
	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(c);
	if ((r = ask(c, "check-in (100)", 100, 5))) {
		out(" serverversion="); outn(xpc_dictionary_get_uint64(r, "serverversion"));
		out(xpc_get_type(xpc_dictionary_get_value(r, "serverversion")) == &_xpc_type_uint64 ? "u" : "?");
		if (xpc_dictionary_get_uint64(r, "serverversion") != 5 || !xpc_dictionary_get_bool(r, "success")) bad = 1;
		out("\n");
	}
	if ((r = ask(c, "info page (110)", 110, 0))) {
		xpc_object_t p = xpc_dictionary_get_value(r, "lsinfopage");
		out(" lsinfopage="); out(p && xpc_get_type(p) == &_xpc_type_shmem ? "shmem" : "-");
		if (!p || xpc_get_type(p) != &_xpc_type_shmem || !xpc_dictionary_get_bool(r, "success")) bad = 1;
		out("\n");
	}
	if ((r = ask(c, "unknown application (505)", 505, 0))) { out("\n"); if (xpc_dictionary_get_bool(r, "success")) bad = 1; }
	return bad;
}
