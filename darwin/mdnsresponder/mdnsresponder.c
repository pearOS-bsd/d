/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * mdnsresponder for pearOS: the XPC service "com.apple.dnssd.service" of the Mac's mDNSResponder, the one that
 * libdns_services / Network.framework (nw_resolver, so CFNetwork, NSURLSession and WebKit's Networking process) ask for a
 * host name: dnssd_getaddrinfo_*().  Wire compatible with macOS 26.7.2; the message format is Apple's
 * (apple-oss-distributions/mDNSResponder, mDNSMacOSX/dnssd_xpc.[ch], dnssd_server.c, Apache-2.0; cross-checked against the
 * client in the dyld cache of 26.7.2 and against the real daemon on the Mac VM).  Protocol notes: docs/development/MDNSRESPONDER.md.
 *
 * Messages (xpc dictionaries on a Mach service connection, not an xpc pipe):
 *   client -> server   {command "getaddrinfo", id uint64, params {hostname, flags, interface_index, protocols (all three required, else
 *                      BadParam as the real daemon), service_scheme, ...}}  answered at once by {error int64 0}, and later by
 *   server -> client   {id, error 0, results [ {error, flags, interface_index, rname, rtype, rclass, rprotocol, rdata,
 *                      cname_update [names], negative_reason} ... ]}    (a failed request: {id, error})
 *   client -> server   {command "stop", id}    answered by {error 0}, or BadReference when the id is unknown
 *   server -> client   {command "keepalive"}   (Apple sends it on idle sessions; the client answers; we never send it)
 * Every address is a result with kDNSServiceFlagsAdd and rname = the name after the CNAMEs, with its trailing dot; a record type
 * without an answer is a result with error NoSuchRecord, an empty rdata and a negative_reason (the real daemon sends these when the
 * client asks for intermediate results; we always send them, which every client takes).
 *
 * The names: localhost and *.localhost, literal addresses, /etc/hosts, *.local through the system's Bonjour daemon (multicast, dns_sd),
 * then unicast DNS (resolve.h).  No Apple file, no libinfo.  A request runs on a global queue, never on the serial queue of the service.
 *
 * mdnsresponder                      serve com.apple.dnssd.service (the job of launchd/com.apple.mDNSResponder.plist)
 * mdnsresponder -v                   log every request on stderr
 * mdnsresponder name=NAME            other service name (tests on a Mac, next to the real daemon)
 * mdnsresponder hosts=PATH resolv=PATH    other hosts / resolv.conf files (tests)
 */
typedef void *xpc_object_t;
typedef void *dq;
typedef unsigned long size_t;

extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern xpc_object_t xpc_connection_create_mach_service(const char *name, dq q, unsigned long flags);
extern void xpc_connection_set_target_queue(xpc_object_t c, dq q);
extern void xpc_connection_resume(xpc_object_t c);
extern void xpc_connection_send_message(xpc_object_t c, xpc_object_t m);
extern int xpc_connection_get_pid(xpc_object_t c);
extern xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n);
extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t m);
extern xpc_object_t xpc_dictionary_get_value(xpc_object_t d, const char *k);
extern const char *xpc_dictionary_get_string(xpc_object_t d, const char *k);
extern unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_value(xpc_object_t d, const char *k, xpc_object_t v);
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long v);
extern void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long v);
extern void xpc_dictionary_set_data(xpc_object_t d, const char *k, const void *p, size_t n);
extern xpc_object_t xpc_array_create(const xpc_object_t *o, size_t n);
extern void xpc_array_append_value(xpc_object_t a, xpc_object_t v);
extern xpc_object_t xpc_string_create(const char *s);
extern void xpc_retain(xpc_object_t o);
extern void xpc_release(xpc_object_t o);
extern void *xpc_get_type(xpc_object_t o);
extern const struct _xpc_type_s _xpc_type_dictionary;
extern dq dispatch_queue_create(const char *label, void *attr);
extern dq dispatch_get_global_queue(long id, unsigned long flags);
extern void dispatch_async(dq q, void (^b)(void));
extern void dispatch_main(void);
extern long write(int fd, const void *buf, size_t n);
extern void *malloc(size_t n);
extern void free(void *p);

/* dns_sd.h */
#define kDNSServiceErr_NoError 0
#define kDNSServiceErr_NoMemory (-65539)
#define kDNSServiceErr_BadParam (-65540)
#define kDNSServiceErr_BadReference (-65541)
#define kDNSServiceErr_NoSuchRecord (-65554)
#define kDNSServiceFlagsAdd 0x2
#define kDNSServiceProtocol_IPv4 0x1
#define kDNSServiceProtocol_IPv6 0x2
#define kDNSServiceType_A 1
#define kDNSServiceType_AAAA 28
#define kDNSType_SVCB 64
#define kDNSType_HTTPS 65
#define kDNSServiceClass_IN 1
/* dnssd_negative_reason_t of dnssd_private.h: the order of the cases of dnssd_xpc_result_get_negative_reason; 3 is what the real daemon
 * gives an HTTPS query of localhost (seen on the Mac VM), the others follow the order and the client accepts 0 to 5 */
#define NEG_NO_DATA 1
#define NEG_NXDOMAIN 2
#define NEG_SERVER_ERROR 5

static size_t slen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static void out(const char *s) { write(2, s, slen(s)); }
static int streq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int prefix(const char *s, const char *p) { while (*p && *s == *p) { s++; p++; } return *p == 0; }
static void
outn(long v)
{
	char b[24]; int i = 23;

	b[i] = 0;
	if (v < 0) { out("-"); v = -v; }
	do { b[--i] = '0' + v % 10; v /= 10; } while (v);
	out(b + i);
}
static int
ieq(const char *a, const char *b)		/* equal, ignoring case and one trailing dot (DNS names) */
{
	for (;;) {
		char x = *a, y = *b;

		if (x >= 'A' && x <= 'Z') x += 32;
		if (y >= 'A' && y <= 'Z') y += 32;
		if (x == '.' && a[1] == 0) x = 0;
		if (y == '.' && b[1] == 0) y = 0;
		if (x != y) return (0);
		if (x == 0) return (1);
		a++; b++;
	}
}

static int verbose;
static dq q;					/* the serial queue of the service: the list below is touched only there */

#include "resolve.h"

/* ---- the running getaddrinfo requests of every client ---- */

struct req {
	struct req *next;
	xpc_object_t peer;			/* retained */
	unsigned long id;
	int cancelled;
	int busy;				/* a worker still uses it: it is freed there */
};
static struct req *reqs;

static struct req *
req_find(xpc_object_t peer, unsigned long id)
{
	struct req *r;

	for (r = reqs; r; r = r->next) if (r->peer == peer && r->id == id) return (r);
	return (0);
}
static void
req_free(struct req *r)
{
	struct req **p;

	for (p = &reqs; *p; p = &(*p)->next) if (*p == r) { *p = r->next; break; }
	r->cancelled = 1;			/* a worker that still holds it sees this and drops its answer */
	xpc_release(r->peer);
	if (!r->busy) free(r);
}

/* ---- the answer ---- */

static xpc_object_t
result_dict(long err, const char *rname, int rtype, const void *rdata, size_t rlen, long neg, unsigned int ifindex, int proto)
{
	xpc_object_t d = xpc_dictionary_create(0, 0, 0);

	xpc_dictionary_set_int64(d, "error", err);
	xpc_dictionary_set_uint64(d, "flags", kDNSServiceFlagsAdd);
	xpc_dictionary_set_uint64(d, "interface_index", ifindex);
	xpc_dictionary_set_string(d, "rname", rname);
	xpc_dictionary_set_uint64(d, "rtype", (unsigned long)rtype);
	xpc_dictionary_set_uint64(d, "rclass", kDNSServiceClass_IN);
	xpc_dictionary_set_uint64(d, "rprotocol", (unsigned long)proto);
	xpc_dictionary_set_data(d, "rdata", rdata ? rdata : "", rlen);
	if (neg) xpc_dictionary_set_int64(d, "negative_reason", neg);
	return (d);
}

/* the results array: the addresses (or the HTTPS records) of every query, or one negative result for a query without answer; the
 * CNAMEs of a chain go in cname_update of the first result of the query, as Apple's server does when the chain changed */
static xpc_object_t
build_results(struct qres *res, int nres)
{
	xpc_object_t arr = xpc_array_create(0, 0);
	int i, k, c;

	for (i = 0; i < nres; i++) {
		struct qres *r = &res[i];

		if (r->n == 0) {
			xpc_object_t d = result_dict(kDNSServiceErr_NoSuchRecord, r->final, r->type, 0, 0, r->neg, r->ifindex, r->proto);

			xpc_array_append_value(arr, d);
			xpc_release(d);
			continue;
		}
		for (k = 0; k < r->n; k++) {
			xpc_object_t d = result_dict(kDNSServiceErr_NoError, r->final, r->type, r->d[k], (size_t)r->len[k], 0, r->ifindex, r->proto);

			if (k == 0 && r->ncn > 0) {
				xpc_object_t cn = xpc_array_create(0, 0);

				for (c = 0; c < r->ncn; c++) {
					xpc_object_t s = xpc_string_create(r->cn[c]);

					xpc_array_append_value(cn, s);
					xpc_release(s);
				}
				xpc_dictionary_set_value(d, "cname_update", cn);
				xpc_release(cn);
			}
			xpc_array_append_value(arr, d);
			xpc_release(d);
		}
	}
	return (arr);
}

struct job {
	struct req *r;
	char *host;
	char *scheme;				/* service_scheme, or 0 */
	unsigned long protocols;
};

static char *
sdup(const char *s)
{
	size_t n = slen(s) + 1, i;
	char *p = malloc(n);

	if (p) for (i = 0; i < n; i++) p[i] = s[i];
	return (p);
}

static void
job_work(struct job *j)
{
	struct qres *res = malloc(sizeof(struct qres) * 3);
	xpc_object_t arr;
	int nres = res ? resolve(j->host, j->protocols, j->scheme, res) : 0;

	arr = build_results(res, nres);
	if (verbose) {
		int i;

		out("mdnsresponder: resolved "); out(j->host);
		for (i = 0; i < nres; i++) { out(" type "); outn(res[i].type); out(": "); outn(res[i].n); if (res[i].n == 0) { out(" (negative "); outn(res[i].neg); out(")"); } }
		out("\n");
	}
	free(res);
	dispatch_async(q, ^{
		struct req *r = j->r;

		if (nres > 0 && !r->cancelled && req_find(r->peer, r->id) == r) {
			xpc_object_t m = xpc_dictionary_create(0, 0, 0);

			xpc_dictionary_set_uint64(m, "id", r->id);
			xpc_dictionary_set_int64(m, "error", kDNSServiceErr_NoError);
			xpc_dictionary_set_value(m, "results", arr);
			xpc_connection_send_message(r->peer, m);
			xpc_release(m);
			if (verbose) { out("mdnsresponder: answered id "); outn((long)r->id); out("\n"); }
		}
		xpc_release(arr);
		r->busy = 0;
		if (r->cancelled) free(r);	/* req_free left the struct to the worker */
		free(j->host); free(j->scheme); free(j);
	});
}

/* ---- the service ---- */

static long
handle_getaddrinfo(xpc_object_t peer, xpc_object_t m)
{
	unsigned long id = xpc_dictionary_get_uint64(m, "id");
	xpc_object_t params = xpc_dictionary_get_value(m, "params");
	const char *host, *scheme;
	struct req *r;
	struct job *j;

	if (xpc_dictionary_get_value(m, "id") == 0 || params == 0 || xpc_get_type(params) != (void *)&_xpc_type_dictionary) return (kDNSServiceErr_BadParam);
	host = xpc_dictionary_get_string(params, "hostname");
	if (host == 0 || host[0] == 0 || slen(host) > 253) return (kDNSServiceErr_BadParam);
	/* the real daemon refuses a request without these three (dnssd_xpc_parameters_get_flags / interface_index / protocols: "valid") */
	if (xpc_dictionary_get_value(params, "flags") == 0 || xpc_dictionary_get_value(params, "interface_index") == 0 ||
	    xpc_dictionary_get_value(params, "protocols") == 0) return (kDNSServiceErr_BadParam);
	if (req_find(peer, id)) return (kDNSServiceErr_BadParam);
	scheme = xpc_dictionary_get_string(params, "service_scheme");
	if (scheme && slen(scheme) > 90) return (kDNSServiceErr_BadParam);
	r = malloc(sizeof(*r)); j = malloc(sizeof(*j));
	if (!r || !j) { free(r); free(j); return (kDNSServiceErr_NoMemory); }
	r->next = reqs; reqs = r; xpc_retain(peer); r->peer = peer; r->id = id; r->cancelled = 0; r->busy = 1;
	j->r = r; j->host = sdup(host); j->scheme = scheme ? sdup(scheme) : 0; j->protocols = xpc_dictionary_get_uint64(params, "protocols");
	if (verbose) { out("mdnsresponder: pid "); outn(xpc_connection_get_pid(peer)); out(" getaddrinfo id "); outn((long)id); out(" "); out(host); out(" protocols "); outn((long)j->protocols); if (scheme) { out(" scheme "); out(scheme); } out("\n"); }
	dispatch_async(dispatch_get_global_queue(0, 0), ^{ job_work(j); });
	return (kDNSServiceErr_NoError);
}

static void
handle(xpc_object_t peer, xpc_object_t m)
{
	const char *cmd;
	xpc_object_t r;
	long err;

	if (xpc_get_type(m) != (void *)&_xpc_type_dictionary) {		/* an error of the connection: the client is gone */
		struct req *x, *next;

		for (x = reqs; x; x = next) { next = x->next; if (x->peer == peer) req_free(x); }
		if (verbose) { out("mdnsresponder: connection of pid "); outn(xpc_connection_get_pid(peer)); out(" ended\n"); }
		return;
	}
	cmd = xpc_dictionary_get_string(m, "command");
	if (cmd && streq(cmd, "getaddrinfo")) err = handle_getaddrinfo(peer, m);
	else if (cmd && streq(cmd, "stop")) {
		struct req *x = xpc_dictionary_get_value(m, "id") ? req_find(peer, xpc_dictionary_get_uint64(m, "id")) : 0;

		if (x) { req_free(x); err = kDNSServiceErr_NoError; } else err = kDNSServiceErr_BadReference;
	} else err = kDNSServiceErr_BadParam;			/* also a "keepalive" reply, which has no command: nothing to answer */
	if ((r = xpc_dictionary_create_reply(m)) == 0) return;		/* a message that wants no answer */
	xpc_dictionary_set_int64(r, "error", err);
	xpc_connection_send_message(peer, r);
	xpc_release(r);
}

int
main(int argc, char **argv)
{
	const char *name = "com.apple.dnssd.service";
	xpc_object_t svc;
	int i;

	for (i = 1; i < argc; i++) {
		if (streq(argv[i], "-v")) verbose = 1;
		else if (prefix(argv[i], "name=")) name = argv[i] + 5;
		else if (prefix(argv[i], "hosts=")) hosts_path = argv[i] + 6;
		else if (prefix(argv[i], "resolv=")) resolv_path = argv[i] + 7;
	}
	q = dispatch_queue_create("com.apple.mDNSResponder.dnssd", 0);
	svc = xpc_connection_create_mach_service(name, q, 1 /* XPC_CONNECTION_MACH_SERVICE_LISTENER */);
	xpc_connection_set_event_handler(svc, ^(xpc_object_t peer) {
		if (xpc_get_type(peer) == (void *)&_xpc_type_dictionary) return;	/* an error of the listener */
		xpc_connection_set_target_queue(peer, q);
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) { handle(peer, m); });
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(svc);
	out("mdnsresponder: serving "); out(name); out("\n");
	dispatch_main();
	return (0);
}
