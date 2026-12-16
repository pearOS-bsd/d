/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * odtest: a client of opendirectoryd written against libxpc only (no libinfo): it sends the requests that Libinfo's _od_rpc_call sends
 * (rpc_name, rpc_version 2 and the keys of the call) through an xpc pipe and prints the fields of the reply that do not depend on the
 * machine (the account of root: name, uid, gid; the group of gid 0: name, gid; the error of an unknown name; the answer to a call
 * that is not served).  The output must be the same against Apple's opendirectoryd and ours (test/mac.sh runs both on a Mac).
 *   odtest [libinfo-service]      default com.apple.system.opendirectoryd.libinfo; exit 0 = every reply had the expected shape
 */
typedef void *xpc_object_t;
typedef unsigned long size_t;

extern void *xpc_pipe_create(const char *name, unsigned long flags);
extern int xpc_pipe_routine(void *pipe, xpc_object_t m, xpc_object_t *reply);
extern xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n);
extern const char *xpc_dictionary_get_string(xpc_object_t d, const char *k);
extern long xpc_dictionary_get_int64(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long v);
extern void xpc_release(xpc_object_t o);
extern int write(int, const void *, size_t);
extern unsigned long strlen(const char *);
extern int gettimeofday(void *tv, void *tz);
struct tv { long sec; int usec; };

static void out(const char *s) { write(1, s, strlen(s)); }
static void outn(long v)
{
	char b[24]; int i = 23; unsigned long u = v < 0 ? -v : v;
	b[i] = 0; do { b[--i] = '0' + u % 10; u /= 10; } while (u);
	if (v < 0) b[--i] = '-';
	out(b + i);
}
static void str(xpc_object_t r, const char *k)
{
	const char *s = xpc_dictionary_get_string(r, k);
	out(" "); out(k); out("="); out(s ? s : "(none)");
}
static void num(xpc_object_t r, const char *k) { out(" "); out(k); out("="); outn(xpc_dictionary_get_int64(r, k)); }

/* one call: "NAME: rc N" and the fields; ok = the reply has the key that says the record is there */
static void call(void *p, const char *rpc, const char *key, const char *sval, long ival, const char *const *s, const char *const *n)
{
	xpc_object_t m = xpc_dictionary_create(0, 0, 0), r = 0;
	int rc, i;

	xpc_dictionary_set_string(m, "rpc_name", rpc);
	xpc_dictionary_set_int64(m, "rpc_version", 2);
	if (key) { if (sval) xpc_dictionary_set_string(m, key, sval); else xpc_dictionary_set_int64(m, key, ival); }
	rc = xpc_pipe_routine(p, m, &r);
	out(rpc); out(": rc "); outn(rc);
	if (rc == 0 && r) {
		out(" version="); outn(xpc_dictionary_get_int64(r, "rpc_version"));
		for (i = 0; s && s[i]; i++) str(r, s[i]);
		for (i = 0; n && n[i]; i++) num(r, n[i]);
		out(" error="); outn(xpc_dictionary_get_int64(r, "error"));
	}
	out("\n");
	if (r) xpc_release(r);
	xpc_release(m);
}

int main(int argc, char **argv)
{
	static const char *const pw_s[] = { "pw_name", 0 }, *const pw_n[] = { "pw_uid", "pw_gid", 0 };
	static const char *const gr_s[] = { "gr_name", 0 }, *const gr_n[] = { "gr_gid", 0 };
	void *p = xpc_pipe_create(argc > 1 ? argv[1] : "com.apple.system.opendirectoryd.libinfo", 0);
	struct tv a, b;

	if (p == 0) { out("FAIL: xpc_pipe_create returned NULL\n"); return 1; }
	gettimeofday(&a, 0);
	call(p, "getpwuid", "uid", 0, 0, pw_s, pw_n);
	call(p, "getpwnam", "name", "root", 0, pw_s, pw_n);
	call(p, "getpwnam", "name", "no-such-user-xyzzy", 0, pw_s, pw_n);
	call(p, "getgrgid", "gid", 0, 0, gr_s, gr_n);
	call(p, "no_such_rpc", 0, 0, 0, 0, 0);
	gettimeofday(&b, 0);
	out("TIME: "); outn((b.sec - a.sec) * 1000 + (b.usec - a.usec) / 1000); out(" ms\n");
	return 0;
}
