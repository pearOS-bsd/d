/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * tcctest: a client of tccd written against libxpc only (no TCC.framework): it sends the dictionaries that libTCC sends
 * ({function: "TCCAccessRequest", service, preflight, target_token, TCCD_MSG_ID}, research/docs/TCC-WIRE.md section 2) over an xpc connection
 * to the system instance and prints the fields of each reply that do not depend on the machine (section 3).
 *   tcctest [service [v]]  default com.apple.tccd.system; v: also print the description of every reply; exit 0 = every case got a dictionary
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
extern void xpc_dictionary_set_bool(xpc_object_t d, const char *k, _Bool v);
extern _Bool xpc_dictionary_get_bool(xpc_object_t d, const char *k);
extern char *xpc_copy_description(xpc_object_t o);
extern unsigned long xpc_dictionary_get_count(xpc_object_t d);
extern void *xpc_get_type(xpc_object_t o);
extern void xpc_release(xpc_object_t o);
extern void free(void *);
extern int getpid(void);
extern int write(int, const void *, size_t);
extern unsigned long strlen(const char *);
extern char _xpc_type_dictionary, _xpc_type_int64, _xpc_type_uint64;
extern unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);

static int bad, verbose, seq;
static void out(const char *s) { write(1, s, strlen(s)); }
static void outn(long v)
{
	char b[24]; int i = 23; unsigned long u = v < 0 ? -v : v;
	b[i] = 0; do { b[--i] = '0' + u % 10; u /= 10; } while (u);
	if (v < 0) b[--i] = '-';
	out(b + i);
}
static int isdict(xpc_object_t r) { return r && xpc_get_type(r) == &_xpc_type_dictionary; }
/* the type is part of the wire: i = int64, u = uint64 */
static void num(xpc_object_t r, const char *k)
{
	xpc_object_t v = xpc_dictionary_get_value(r, k);
	out(" "); out(k); out("=");
	if (!v) { out("-"); return; }
	if (xpc_get_type(v) == &_xpc_type_uint64) { outn(xpc_dictionary_get_uint64(r, k)); out("u"); }
	else if (xpc_get_type(v) == &_xpc_type_int64) { outn(xpc_dictionary_get_int64(r, k)); out("i"); }
	else out("other");
}
static void flag(xpc_object_t r, const char *k) { out(" "); out(k); out("="); if (xpc_dictionary_get_value(r, k)) outn(xpc_dictionary_get_bool(r, k)); else out("-"); }

/* function == 0: no "function" key; service == 0: no "service" key; pre: the "preflight" value */
static void ask(xpc_object_t c, const char *label, const char *function, const char *service, int pre)
{
	xpc_object_t m = xpc_dictionary_create(0, 0, 0), r;
	char id[32]; int i = 0; long p = getpid(); char t[24]; int n = 0;
	if (function) xpc_dictionary_set_string(m, "function", function);
	if (service) xpc_dictionary_set_string(m, "service", service);
	if (pre >= 0) xpc_dictionary_set_bool(m, "preflight", pre);
	do { t[n++] = '0' + p % 10; p /= 10; } while (p);
	while (n) id[i++] = t[--n];
	id[i++] = '.'; id[i++] = '0' + ++seq; id[i] = 0;
	xpc_dictionary_set_string(m, "TCCD_MSG_ID", id);
	r = xpc_connection_send_message_with_reply_sync(c, m);
	xpc_release(m);
	out(label); out(":");
	if (!isdict(r)) { out(" reply not-a-dictionary\n"); bad = 1; return; }
	out(" keys="); outn(xpc_dictionary_get_count(r));
	flag(r, "result"); flag(r, "preflight_unknown"); num(r, "auth_value"); num(r, "auth_reason"); num(r, "auth_version"); num(r, "prompt_type"); num(r, "auth_error_code");
	out(" auth_error_string="); out(xpc_dictionary_get_string(r, "auth_error_string") ? xpc_dictionary_get_string(r, "auth_error_string") : "-");
	out("\n");
	if (verbose) { char *d = xpc_copy_description(r); if (d) { out(d); out("\n"); free(d); } }
}

int main(int argc, char **argv)
{
	const char *name = argc > 1 ? argv[1] : "com.apple.tccd.system";
	xpc_object_t c = xpc_connection_create_mach_service(name, 0, 2 /* XPC_CONNECTION_MACH_SERVICE_PRIVILEGED */);
	verbose = argc > 2;
	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(c);
	/* section 4: what the system instance answers with no row */
	ask(c, "preflight ListenEvent", "TCCAccessRequest", "kTCCServiceListenEvent", 1);
	ask(c, "preflight Accessibility", "TCCAccessRequest", "kTCCServiceAccessibility", 1);
	ask(c, "preflight ScreenCapture", "TCCAccessRequest", "kTCCServiceScreenCapture", 1);
	ask(c, "preflight DeveloperTool", "TCCAccessRequest", "kTCCServiceDeveloperTool", 1);
	ask(c, "preflight SystemPolicyAllFiles", "TCCAccessRequest", "kTCCServiceSystemPolicyAllFiles", 1);
	ask(c, "request PostEvent", "TCCAccessRequest", "kTCCServicePostEvent", 0);
	ask(c, "preflight bogus service", "TCCAccessRequest", "kTCCServiceBogus", 1);
	ask(c, "iOS-only service", "TCCAccessRequest", "kTCCServiceFaceID", 1);
	ask(c, "no service key", "TCCAccessRequest", 0, 1);
	ask(c, "unknown function", "TCCNoSuchFunction", "kTCCServiceListenEvent", 1);
	ask(c, "no function key", 0, "kTCCServiceListenEvent", 1);
	return bad;
}
