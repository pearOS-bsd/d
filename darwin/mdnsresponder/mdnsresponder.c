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
 *   client -> server   {command "getaddrinfo", id uint64, params {hostname, flags, interface_index, protocols, service_scheme, ...}}
 *                      answered at once by {error int64 0} (or an error: BadParam, ...), and later by unsolicited messages
 *   server -> client   {id, error 0, results [ {error, flags, interface_index, rname, rtype, rclass, rprotocol, rdata,
 *                      cname_update [names], negative_reason} ... ]}     (no results at all when the request failed: {id, error})
 *   client -> server   {command "stop", id}    answered by {error 0}, or BadReference when the id is unknown
 *   server -> client   {command "keepalive"}   (Apple sends it on idle sessions; the client answers; we never send it)
 * Every address is a result with kDNSServiceFlagsAdd; a family without an address is a result with error NoSuchRecord, an empty rdata
 * and a negative_reason, so the client knows that the answer for that family is complete (mDNSResponder does the same).
 *
 * The names are resolved by getaddrinfo(3) of the system library, which on pearOS reaches the system's name service (the Mac's
 * libinfo: /etc/hosts, then the mDNSResponder of the FreeBSD package through /var/run/mDNSResponder, or the resolver of the host).
 * It runs on a global queue, never on the serial queue of the service.
 *
 * mdnsresponder                      serve com.apple.dnssd.service (the job of launchd/com.apple.mDNSResponder.plist)
 * mdnsresponder -v                   log every request on stderr
 * mdnsresponder name=NAME            other service name (tests on a Mac, next to the real daemon)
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
extern xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n);
extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t m);
extern xpc_object_t xpc_dictionary_get_value(xpc_object_t d, const char *k);
extern const char *xpc_dictionary_get_string(xpc_object_t d, const char *k);
extern unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern int xpc_dictionary_get_bool(xpc_object_t d, const char *k);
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

/* Darwin's <netdb.h> / <sys/socket.h>, by hand (no SDK here) */
struct addrinfo {
	int ai_flags, ai_family, ai_socktype, ai_protocol;
	unsigned int ai_addrlen;
	char *ai_canonname;
	unsigned char *ai_addr;			/* struct sockaddr: len, family, then sin_port / sin_addr at 4, sin6_addr at 8 */
	struct addrinfo *ai_next;
};
extern int getaddrinfo(const char *host, const char *serv, const struct addrinfo *hints, struct addrinfo **res);
extern void freeaddrinfo(struct addrinfo *ai);
#define AI_CANONNAME 0x2
#define AF_INET_ 2
#define AF_INET6_ 30
#define SOCK_STREAM_ 1

/* dns_sd.h */
#define kDNSServiceErr_NoError 0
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
/* dnssd_negative_reason_t of dnssd_private.h (the order of the cases of dnssd_xpc_result_get_negative_reason) */
#define NEG_NO_DATA 1
#define NEG_NXDOMAIN 2
#define NEG_SERVER_ERROR 5
/* dnssd_getaddrinfo_result_protocol_t: where the answer came from; 0 = not known, as a result from a local source */
#define RPROTO_NONE 0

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
static dq q;					/* the serial queue of the service: every list below is touched only there */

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
result_dict(long err, const char *rname, int rtype, const void *rdata, size_t rlen, long neg)
{
	xpc_object_t d = xpc_dictionary_create(0, 0, 0);

	xpc_dictionary_set_int64(d, "error", err);
	xpc_dictionary_set_uint64(d, "flags", kDNSServiceFlagsAdd);
	xpc_dictionary_set_uint64(d, "interface_index", 0);
	xpc_dictionary_set_string(d, "rname", rname);
	xpc_dictionary_set_uint64(d, "rtype", (unsigned long)rtype);
	xpc_dictionary_set_uint64(d, "rclass", kDNSServiceClass_IN);
	xpc_dictionary_set_uint64(d, "rprotocol", RPROTO_NONE);
	xpc_dictionary_set_data(d, "rdata", rdata ? rdata : "", rlen);
	if (neg) xpc_dictionary_set_int64(d, "negative_reason", neg);
	return (d);
}

/* the results of one family: its addresses, or one negative result; the canonical name (when it differs from the asked name) is the
 * record name and the one entry of cname_update, so the client's list of CNAMEs ends at the real name as Apple's */
static int
family_results(xpc_object_t arr, const char *host, int family, int *rcp)
{
	struct addrinfo hints, *res = 0, *a;
	const char *canon = host;
	int rtype = family == AF_INET_ ? kDNSServiceType_A : kDNSServiceType_AAAA, n = 0, rc;
	xpc_object_t first = 0;

	hints.ai_flags = AI_CANONNAME; hints.ai_family = family; hints.ai_socktype = SOCK_STREAM_; hints.ai_protocol = 0;
	hints.ai_addrlen = 0; hints.ai_canonname = 0; hints.ai_addr = 0; hints.ai_next = 0;
	rc = getaddrinfo(host, 0, &hints, &res);
	*rcp = rc;
	if (rc == 0 && res) {
		if (res->ai_canonname && res->ai_canonname[0]) canon = res->ai_canonname;
		for (a = res; a; a = a->ai_next) {
			xpc_object_t d;

			if (a->ai_family != family || a->ai_addr == 0) continue;
			d = result_dict(0, canon, rtype, a->ai_addr + (family == AF_INET_ ? 4 : 8), family == AF_INET_ ? 4 : 16, 0);
			if (!first) first = d;
			xpc_array_append_value(arr, d);
			if (d != first) xpc_release(d);
			n++;
		}
		if (first && !ieq(canon, host)) {
			xpc_object_t cn = xpc_array_create(0, 0), s = xpc_string_create(canon);

			xpc_array_append_value(cn, s);
			xpc_release(s);
			xpc_dictionary_set_value(first, "cname_update", cn);
			xpc_release(cn);
		}
		if (first) xpc_release(first);
	}
	if (res) freeaddrinfo(res);
	return (n);
}

/* the negative result of a family without an address: "no data" when the name has an address of the other family, NXDOMAIN when it
 * has none and the system library says "no such name" (EAI_NONAME 8, EAI_NODATA 7), a server error for any other failure (EAI_AGAIN ...) */
static void
negative_result(xpc_object_t arr, const char *name, int rtype, int rc, int other_found)
{
	long neg = other_found ? NEG_NO_DATA : (rc == 8 || rc == 7 ? NEG_NXDOMAIN : NEG_SERVER_ERROR);
	xpc_object_t d = result_dict(kDNSServiceErr_NoSuchRecord, name, rtype, 0, 0, neg);

	xpc_array_append_value(arr, d);
	xpc_release(d);
}

struct job {
	struct req *r;
	char *host;
	unsigned long protocols;
	char *scheme_name;			/* the name of the SVCB / HTTPS query, or 0 */
	int scheme_type;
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
	xpc_object_t arr = xpc_array_create(0, 0);
	int want4 = (j->protocols & kDNSServiceProtocol_IPv4) || !(j->protocols & kDNSServiceProtocol_IPv6);
	int want6 = (j->protocols & kDNSServiceProtocol_IPv6) || !(j->protocols & kDNSServiceProtocol_IPv4);
	int n4 = 0, n6 = 0, rc4 = 0, rc6 = 0, any;
	long neg;

	if (want4) n4 = family_results(arr, j->host, AF_INET_, &rc4);
	if (want6) n6 = family_results(arr, j->host, AF_INET6_, &rc6);
	any = n4 + n6 > 0;
	if (want4 && n4 == 0) negative_result(arr, j->host, kDNSServiceType_A, rc4, any);
	if (want6 && n6 == 0) negative_result(arr, j->host, kDNSServiceType_AAAA, rc6, any);
	neg = any ? NEG_NO_DATA : (rc4 == 8 || rc4 == 7 || rc6 == 8 || rc6 == 7 ? NEG_NXDOMAIN : NEG_SERVER_ERROR);
	if (j->scheme_name) {		/* the HTTPS / SVCB record: there is none (a resolver of /etc/hosts and the system library gives none) */
		xpc_object_t d = result_dict(kDNSServiceErr_NoSuchRecord, j->scheme_name, j->scheme_type, 0, 0, neg);

		xpc_array_append_value(arr, d);
		xpc_release(d);
	}
	dispatch_async(q, ^{
		struct req *r = j->r;

		if (!r->cancelled && req_find(r->peer, r->id) == r) {
			xpc_object_t m = xpc_dictionary_create(0, 0, 0);

			xpc_dictionary_set_uint64(m, "id", r->id);
			xpc_dictionary_set_int64(m, "error", kDNSServiceErr_NoError);
			xpc_dictionary_set_value(m, "results", arr);
			xpc_connection_send_message(r->peer, m);
			xpc_release(m);
			if (verbose) { out("mdnsresponder: answered id "); outn((long)r->id); out(" for "); out(j->host); out(neg == NEG_NXDOMAIN ? " (no such name)\n" : "\n"); }
		}
		xpc_release(arr);
		r->busy = 0;
		if (r->cancelled) free(r);	/* req_free left the struct to the worker */
		free(j->host); free(j->scheme_name); free(j);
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
	if (host == 0 || host[0] == 0) return (kDNSServiceErr_BadParam);
	if (req_find(peer, id)) return (kDNSServiceErr_BadParam);
	r = malloc(sizeof(*r)); j = malloc(sizeof(*j));
	if (!r || !j) { free(r); free(j); return (-65539); }	/* NoMemory */
	r->next = reqs; reqs = r; xpc_retain(peer); r->peer = peer; r->id = id; r->cancelled = 0; r->busy = 1;
	j->r = r; j->host = sdup(host); j->protocols = xpc_dictionary_get_uint64(params, "protocols"); j->scheme_name = 0; j->scheme_type = 0;
	if ((scheme = xpc_dictionary_get_string(params, "service_scheme")) != 0) {
		/* "_443._https" asks for the HTTPS record of the host itself, any other scheme for an SVCB record of "<scheme>.<host>" */
		if (ieq(scheme, "_443._https")) { j->scheme_name = sdup(host); j->scheme_type = kDNSType_HTTPS; }
		else {
			size_t a = slen(scheme), b = slen(host), i;

			j->scheme_name = malloc(a + b + 2);
			if (j->scheme_name) {
				for (i = 0; i < a; i++) j->scheme_name[i] = scheme[i];
				j->scheme_name[a] = '.';
				for (i = 0; i <= b; i++) j->scheme_name[a + 1 + i] = host[i];
			}
			j->scheme_type = kDNSType_SVCB;
		}
	}
	if (verbose) { out("mdnsresponder: pid "); outn(xpc_connection_get_pid(peer)); out(" getaddrinfo id "); outn((long)id); out(" "); out(host); out(" protocols "); outn((long)j->protocols); out("\n"); }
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
