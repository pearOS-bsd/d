/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * The XPC service "com.apple.dnssd.service" (libdns_services, so Network.framework, CFNetwork and WebKit: dnssd_getaddrinfo_*) inside
 * Apple's mDNSResponder.  Apple's server of it (mDNSMacOSX/dnssd_server.c) needs headers that are not published (dnssd_private.h, libmdns,
 * CoreUtils), so this file takes its place: it reads the same messages and starts the same client requests of the daemon
 * (GetAddrInfoClientRequestStart, QueryRecordClientRequestStart), which answer from /etc/hosts, the cache, unicast and multicast DNS.
 *
 *   client -> server   {command "getaddrinfo", id, params {hostname, flags, interface_index, protocols, service_scheme}}  -> {error}
 *   server -> client   {id, error 0, results [{error, flags, interface_index, rname, rtype, rclass, rprotocol, rdata, cname_update,
 *                      negative_reason}]}, again for every change, until {command "stop", id} -> {error}
 *
 * The daemon is one thread with a select loop.  The XPC handlers run on a dispatch queue: they put the message in a list and wake the
 * loop through a pipe, so the core is touched by the loop's thread only.
 *
 * The same file holds the loop's other additions: /etc/hosts (Apple's code, etchosts.c) and /etc/resolv.conf are read again when they change.
 */
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dispatch/dispatch.h>

#include "mDNSEmbeddedAPI.h"
#include "DNSCommon.h"
#include "ClientRequests.h"
#include "mDNSPosix.h"
#include "xpc_decl.h"

extern mDNS mDNSStorage;
extern void pear_etchosts_update(mDNS *m);
#include "uds_daemon.h"

#define MAXRESULTS 32

struct req {
	struct req *next;
	xpc_connection_t peer;		/* retained */
	uint64_t id;
	GetAddrInfoClientRequest gai;
	QueryRecordClientRequest *svcb;	/* the HTTPS / SVCB query of service_scheme, or 0 */
	xpc_object_t results;		/* not sent yet */
	xpc_object_t cnames;		/* CNAMEs seen since the last address */
	int flush;
};
static struct req *reqs;

struct msg { struct msg *next; xpc_connection_t peer; xpc_object_t m; };
static struct msg *first, **last = &first;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int wake[2] = { -1, -1 };

static struct req *
find(xpc_connection_t peer, uint64_t id)
{
	for (struct req *r = reqs; r; r = r->next) if (r->peer == peer && r->id == id) return r;
	return 0;
}

static void
drop(struct req *r)
{
	for (struct req **p = &reqs; *p; p = &(*p)->next) if (*p == r) { *p = r->next; break; }
	GetAddrInfoClientRequestStop(&r->gai);
	if (r->svcb) { QueryRecordClientRequestStop(r->svcb); free(r->svcb); }
	if (r->results) xpc_release(r->results);
	if (r->cnames) xpc_release(r->cnames);
	xpc_release(r->peer);
	free(r);
}

/* one record the core reports for a request */
static void
answer(mDNS *const m, DNSQuestion *q, const ResourceRecord *const rr, mDNSBool expired, QC_result add, DNSServiceErrorType error, void *context)
{
	struct req *r = context;
	char name[MAX_ESCAPED_DOMAIN_NAME];
	const void *data = "";
	size_t len = 0;
	uint64_t flags = 0;
	(void)q;

	if (error && error != kDNSServiceErr_NoSuchRecord) return;
	if (expired && error) return;
	ConvertDomainNameToCString(rr->name, name);
	if (rr->rrtype == kDNSServiceType_CNAME) {
		char target[MAX_ESCAPED_DOMAIN_NAME];
		if (error || add == QC_rmv) return;
		ConvertDomainNameToCString(&rr->rdata->u.name, target);
		if (!r->cnames) r->cnames = xpc_array_create(0, 0);
		/* A and AAAA follow the same chain: each name once */
		for (size_t i = 0; i < xpc_array_get_count(r->cnames); i++) if (!strcmp(xpc_array_get_string(r->cnames, i), target)) return;
		xpc_array_set_string(r->cnames, XPC_ARRAY_APPEND, target);
		return;
	}
	if (!error) {
		if (rr->rrtype == kDNSServiceType_A) { data = rr->rdata->u.ipv4.b; len = 4; }
		else if (rr->rrtype == kDNSServiceType_AAAA) { data = rr->rdata->u.ipv6.b; len = 16; }
		else { data = rr->rdata->u.data; len = rr->rdlength; }
	}
	xpc_object_t d = xpc_dictionary_create(0, 0, 0);
	if (add != QC_rmv) flags |= kDNSServiceFlagsAdd;
	if (expired) flags |= kDNSServiceFlagsExpiredAnswer;
	xpc_dictionary_set_int64(d, "error", error);
	xpc_dictionary_set_uint64(d, "flags", flags);
	xpc_dictionary_set_uint64(d, "interface_index", mDNSPlatformInterfaceIndexfromInterfaceID(m, rr->InterfaceID, mDNStrue));
	xpc_dictionary_set_string(d, "rname", name);
	xpc_dictionary_set_uint64(d, "rtype", rr->rrtype);
	xpc_dictionary_set_uint64(d, "rclass", rr->rrclass & kDNSClass_Mask);
	xpc_dictionary_set_uint64(d, "rprotocol", rr->InterfaceID ? 0 : 1);	/* 1: unicast DNS */
	xpc_dictionary_set_data(d, "rdata", data, len);
	if (error) {
		/* dnssd_negative_reason_t, chosen as dnssd_server.c does */
		int why = add == QC_suppressed ? 3 : rr->InterfaceID ? 1 : rr->rcode == kDNSFlag1_RC_NoErr ? 1 : rr->rcode == kDNSFlag1_RC_NXDomain ? 2 : 5;
		xpc_dictionary_set_int64(d, "negative_reason", why);
	} else if (r->cnames && add != QC_rmv) {
		xpc_dictionary_set_value(d, "cname_update", r->cnames);
		xpc_release(r->cnames);
		r->cnames = 0;
	}
	if (!r->results) r->results = xpc_array_create(0, 0);
	xpc_array_append_value(r->results, d);
	xpc_release(d);
	if (xpc_array_get_count(r->results) >= MAXRESULTS) r->flush = 1;
}

/* send what the core has reported, once it has nothing more ready */
static void
send_results(void)
{
	for (struct req *r = reqs; r; r = r->next) {
		if (!r->results) continue;
		xpc_object_t m = xpc_dictionary_create(0, 0, 0);
		xpc_dictionary_set_uint64(m, "id", r->id);
		xpc_dictionary_set_int64(m, "error", 0);
		xpc_dictionary_set_value(m, "results", r->results);
		xpc_connection_send_message(r->peer, m);
		xpc_release(m);
		xpc_release(r->results);
		r->results = 0;
		r->flush = 0;
	}
}

static int
is_localhost(const char *host)
{
	size_t n = strlen(host);
	if (n && host[n - 1] == '.') n--;
	return n >= 9 && !strncasecmp(host + n - 9, "localhost", 9) && (n == 9 || host[n - 10] == '.');
}

/* the HTTPS / SVCB question of localhost is not asked anywhere: the Mac's daemon answers it "query suppressed" at once */
static void
suppressed(struct req *r, const char *host, int https)
{
	char name[MAX_ESCAPED_DOMAIN_NAME];
	size_t n = strlen(host);
	snprintf(name, sizeof(name), "%s%s", host, n && host[n - 1] == '.' ? "" : ".");
	xpc_object_t d = xpc_dictionary_create(0, 0, 0);
	xpc_dictionary_set_int64(d, "error", kDNSServiceErr_NoSuchRecord);
	xpc_dictionary_set_uint64(d, "flags", kDNSServiceFlagsAdd);
	xpc_dictionary_set_uint64(d, "interface_index", 0);
	xpc_dictionary_set_string(d, "rname", name);
	xpc_dictionary_set_uint64(d, "rtype", https ? kDNSServiceType_HTTPS : kDNSServiceType_SVCB);
	xpc_dictionary_set_uint64(d, "rclass", kDNSServiceClass_IN);
	xpc_dictionary_set_uint64(d, "rprotocol", 0);
	xpc_dictionary_set_data(d, "rdata", "", 0);
	xpc_dictionary_set_int64(d, "negative_reason", 3);
	if (!r->results) r->results = xpc_array_create(0, 0);
	xpc_array_append_value(r->results, d);
	xpc_release(d);
}

static DNSServiceErrorType
start(xpc_connection_t peer, xpc_object_t m)
{
	uint64_t id = xpc_dictionary_get_uint64(m, "id");
	xpc_object_t p = xpc_dictionary_get_value(m, "params");
	static mDNSu32 serial = 0x40000000;	/* request ids of the log, apart from the socket's */

	if (!xpc_dictionary_get_value(m, "id") || !p || xpc_get_type(p) != XPC_TYPE_DICTIONARY) return kDNSServiceErr_BadParam;
	const char *host = xpc_dictionary_get_string(p, "hostname");
	const char *scheme = xpc_dictionary_get_string(p, "service_scheme");
	/* the real daemon refuses a request without these three */
	if (!host || !host[0] || !xpc_dictionary_get_value(p, "flags") || !xpc_dictionary_get_value(p, "interface_index") ||
	    !xpc_dictionary_get_value(p, "protocols") || find(peer, id)) return kDNSServiceErr_BadParam;
	struct req *r = calloc(1, sizeof(*r));
	if (!r) return kDNSServiceErr_NoMemory;
	r->peer = (xpc_connection_t)xpc_retain(peer);
	r->id = id;
	r->next = reqs;
	reqs = r;

	GetAddrInfoClientRequestParams g;
	GetAddrInfoClientRequestParamsInit(&g);
	g.requestID = ++serial;
	g.hostnameStr = host;
	g.interfaceIndex = (mDNSu32)xpc_dictionary_get_uint64(p, "interface_index");
	g.flags = (DNSServiceFlags)xpc_dictionary_get_uint64(p, "flags");	/* as the client sent them */
	g.protocols = (mDNSu32)xpc_dictionary_get_uint64(p, "protocols");
	g.effectivePID = xpc_connection_get_pid(peer);
	g.peerUID = xpc_connection_get_euid(peer);
	mStatus err = GetAddrInfoClientRequestStart(&r->gai, &g, answer, r);
	if (!err && scheme && scheme[0] && is_localhost(host)) suppressed(r, host, !strcmp(scheme, "_443._https"));
	else if (!err && scheme && scheme[0]) {
		char qname[MAX_ESCAPED_DOMAIN_NAME];
		int https = !strcmp(scheme, "_443._https");
		if (strlen(scheme) + strlen(host) + 2 > sizeof(qname)) err = mStatus_BadParamErr;
		else {
			if (https) strlcpy(qname, host, sizeof(qname));
			else snprintf(qname, sizeof(qname), "%s.%s", scheme, host);
			QueryRecordClientRequestParams s;
			QueryRecordClientRequestParamsInit(&s);
			s.requestID = ++serial;
			s.qnameStr = qname;
			s.interfaceIndex = g.interfaceIndex;
			s.flags = g.flags;
			s.qtype = https ? kDNSServiceType_HTTPS : kDNSServiceType_SVCB;
			s.qclass = kDNSServiceClass_IN;
			s.effectivePID = g.effectivePID;
			s.peerUID = g.peerUID;
			r->svcb = calloc(1, sizeof(*r->svcb));
			err = r->svcb ? QueryRecordClientRequestStart(r->svcb, &s, answer, r) : mStatus_NoMemoryErr;
			if (err) { free(r->svcb); r->svcb = 0; }
		}
	}
	if (err) drop(r);
	return err;
}

static void
handle(xpc_connection_t peer, xpc_object_t m)
{
	if (xpc_get_type(m) != XPC_TYPE_DICTIONARY) {	/* the client is gone */
		for (struct req *r = reqs, *next; r; r = next) { next = r->next; if (r->peer == peer) drop(r); }
		return;
	}
	const char *cmd = xpc_dictionary_get_string(m, "command");
	DNSServiceErrorType err = kDNSServiceErr_BadParam;
	if (cmd && !strcmp(cmd, "getaddrinfo")) err = start(peer, m);
	else if (cmd && !strcmp(cmd, "stop")) {
		struct req *r = find(peer, xpc_dictionary_get_uint64(m, "id"));
		if (r) { drop(r); err = kDNSServiceErr_NoError; } else err = kDNSServiceErr_BadReference;
	}
	xpc_object_t reply = xpc_dictionary_create_reply(m);
	if (!reply) return;
	xpc_dictionary_set_int64(reply, "error", err);
	xpc_connection_send_message(peer, reply);
	xpc_release(reply);
}

static void
post(xpc_connection_t peer, xpc_object_t m)
{
	struct msg *n = malloc(sizeof(*n));
	if (!n) return;
	n->next = 0;
	n->peer = (xpc_connection_t)xpc_retain(peer);
	n->m = xpc_retain(m);
	pthread_mutex_lock(&lock);
	*last = n;
	last = &n->next;
	pthread_mutex_unlock(&lock);
	(void)write(wake[1], "", 1);
}

static void
woken(int fd, void *context)
{
	char buf[64];
	(void)context;
	(void)read(fd, buf, sizeof(buf));
	for (;;) {
		pthread_mutex_lock(&lock);
		struct msg *n = first;
		if (n) { first = n->next; if (!first) last = &first; }
		pthread_mutex_unlock(&lock);
		if (!n) break;
		handle(n->peer, n->m);
		xpc_release(n->m);
		xpc_release(n->peer);
		free(n);
	}
}

static void
front_init(void)
{
	if (pipe(wake) || mDNSPosixAddFDToEventLoop(wake[0], woken, 0)) return;
	const char *name = getenv("PEAR_DNSSD_SERVICE");	/* tests on a Mac, next to the real daemon */
	dispatch_queue_t q = dispatch_queue_create("com.apple.mDNSResponder.dnssd", 0);
	xpc_connection_t svc = xpc_connection_create_mach_service(name ? name : "com.apple.dnssd.service", q, XPC_CONNECTION_MACH_SERVICE_LISTENER);
	xpc_connection_set_event_handler(svc, ^(xpc_object_t peer) {
		if (xpc_get_type(peer) != XPC_TYPE_CONNECTION) return;
		xpc_connection_set_target_queue((xpc_connection_t)peer, q);
		xpc_connection_set_event_handler((xpc_connection_t)peer, ^(xpc_object_t m) { post((xpc_connection_t)peer, m); });
		xpc_connection_resume((xpc_connection_t)peer);
	});
	xpc_connection_resume(svc);
}

/* has the file changed since the last call? */
static int
changed(const char *path, struct stat *seen)
{
	struct stat st;
	if (stat(path, &st)) memset(&st, 0, sizeof(st));
	int c = st.st_mtime != seen->st_mtime || st.st_size != seen->st_size || st.st_ino != seen->st_ino;
	*seen = st;
	return c;
}

/* PosixDaemon.c calls this in place of udsserver_init, while it is still root: launchd takes a check-in of the job's own user only */
mStatus
pear_udsserver_init(dnssd_sock_t skts[], const size_t count)
{
	mStatus err = udsserver_init(skts, count);
	if (!err) front_init();
	return err;
}

/* PosixDaemon.c calls this in place of udsserver_idle: once a turn of its loop */
mDNSs32
pear_udsserver_idle(mDNSs32 nextevent)
{
	static struct stat hosts, resolv;
	static int turns;

	if (changed("/etc/resolv.conf", &resolv) && turns++) kill(getpid(), SIGHUP);	/* the daemon reads its servers again */
	if (changed("/etc/hosts", &hosts)) pear_etchosts_update(&mDNSStorage);
	nextevent = udsserver_idle(nextevent);
	send_results();
	mDNSs32 soon = mDNS_TimeNow(&mDNSStorage) + mDNSPlatformOneSecond;	/* the files are looked at every second */
	return nextevent - soon > 0 ? soon : nextevent;
}
