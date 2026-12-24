/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * The name look-up of mdnsresponder: /etc/hosts, then unicast DNS with the servers and search list of /etc/resolv.conf (A, AAAA and
 * the HTTPS / SVCB record, asked together on one UDP socket, EDNS0, CNAME chains followed).  Included by mdnsresponder.c (one
 * translation unit, no libc: only the system calls of libSystem declared below).  It does not use getaddrinfo(3) of the system
 * library, which on the Mac goes through the system's mDNSResponder socket and so would need a second daemon; this one has the
 * real rcode of the answer (NXDOMAIN or no data), which dnssd's negative_reason carries.
 */

/* ---- libSystem ---- */
extern int socket(int domain, int type, int proto);
extern int connect(int s, const void *addr, unsigned int len);
extern long send(int s, const void *buf, size_t n, int flags);
extern long recv(int s, void *buf, size_t n, int flags);
extern int setsockopt(int s, int level, int name, const void *val, unsigned int len);
extern int close(int fd);
extern int open(const char *path, int flags, ...);
extern long read(int fd, void *buf, size_t n);
extern long lseek(int fd, long off, int whence);
extern unsigned int arc4random(void);

#define MAXANS 16			/* answers kept per query */
#define MAXRD 512			/* the longest rdata kept (an HTTPS record is the longest) */
#define MAXCN 8			/* CNAMEs followed */
#define MAXNS 3
#define MAXSEARCH 6
#define NAMELEN 300

static const char *hosts_path = "/etc/hosts", *resolv_path = "/etc/resolv.conf";

/* the result of one query (one record type of one name) */
struct qres {
	int type;				/* kDNSServiceType_A, _AAAA, kDNSType_HTTPS, kDNSType_SVCB */
	int answered;			/* a DNS answer arrived */
	int rcode;
	int n;				/* answers kept */
	long neg;				/* negative_reason when n == 0 */
	unsigned int ifindex;
	int proto;				/* where the answer came from: 1 = unicast DNS, 0 = not DNS (hosts file, localhost, a literal) */
	char final[NAMELEN];		/* the name the answers belong to (after the CNAMEs), with its trailing dot */
	char cn[MAXCN][NAMELEN];		/* the CNAMEs, in order */
	int ncn;
	int len[MAXANS];
	unsigned char d[MAXANS][MAXRD];
};

/* ---- small helpers ---- */

static void
scopy(char *d, const char *s, int max)
{
	int i = 0;

	while (s[i] && i < max - 1) { d[i] = s[i]; i++; }
	d[i] = 0;
}
static void
with_dot(char *d, const char *s)			/* s with exactly one trailing dot */
{
	int n;

	scopy(d, s, NAMELEN - 1);
	n = (int)slen(d);
	if (n == 0 || d[n - 1] != '.') { d[n] = '.'; d[n + 1] = 0; }
}
static int
ends_with(const char *s, const char *suffix)	/* case-insensitive, ignoring one trailing dot of s */
{
	int n = (int)slen(s), m = (int)slen(suffix), i;

	if (n > 0 && s[n - 1] == '.') n--;
	if (n < m) return (0);
	for (i = 0; i < m; i++) {
		char a = s[n - m + i], b = suffix[i];

		if (a >= 'A' && a <= 'Z') a += 32;
		if (a != b) return (0);
	}
	return (1);
}

static int
hexval(char c)
{
	if (c >= '0' && c <= '9') return (c - '0');
	if (c >= 'a' && c <= 'f') return (c - 'a' + 10);
	if (c >= 'A' && c <= 'F') return (c - 'A' + 10);
	return (-1);
}

static int
parse_ip4(const char *s, unsigned char *a)
{
	int i, v, digits;

	for (i = 0; i < 4; i++) {
		v = 0; digits = 0;
		while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; if (++digits > 3 || v > 255) return (0); }
		if (digits == 0) return (0);
		a[i] = (unsigned char)v;
		if (i < 3) { if (*s != '.') return (0); s++; }
	}
	return (*s == 0);
}

static int
parse_ip6(const char *s, unsigned char *a)		/* groups, one "::", no embedded IPv4 and no scope (a scope id is cut) */
{
	unsigned short g[8];
	int n = 0, gap = -1, i, v, digits;

	if (*s == '[') s++;
	if (s[0] == ':' && s[1] == ':') { gap = 0; s += 2; }
	else if (s[0] == ':') return (0);
	while (*s && *s != '%' && *s != ']') {
		v = 0; digits = 0;
		while (hexval(*s) >= 0) { v = v * 16 + hexval(*s); s++; if (++digits > 4) return (0); }
		if (digits == 0 || n >= 8) return (0);
		g[n++] = (unsigned short)v;
		if (*s == ':') {
			s++;
			if (*s == ':') { if (gap >= 0) return (0); gap = n; s++; }
			else if (*s == 0) return (0);
		} else if (*s && *s != '%' && *s != ']') return (0);
	}
	if (gap < 0 && n != 8) return (0);
	if (gap >= 0 && n >= 8) return (0);
	for (i = 0; i < 16; i++) a[i] = 0;
	for (i = 0; i < n; i++) {
		int pos = (gap >= 0 && i >= gap) ? i + (8 - n) : i;

		a[pos * 2] = (unsigned char)(g[i] >> 8); a[pos * 2 + 1] = (unsigned char)g[i];
	}
	return (1);
}

/* the file at path, NUL terminated, in a malloc'd buffer (0 if it cannot be read) */
static char *
slurp(const char *path)
{
	int fd = open(path, 0), n = 0;
	long sz, r;
	char *b;

	if (fd < 0) return (0);
	sz = lseek(fd, 0, 2);
	lseek(fd, 0, 0);
	if (sz < 0 || sz > (1 << 20) || (b = malloc(sz + 1)) == 0) { close(fd); return (0); }
	while (n < sz && (r = read(fd, b + n, sz - n)) > 0) n += (int)r;
	close(fd);
	b[n] = 0;
	return (b);
}

/* ---- configuration: /etc/resolv.conf ---- */

struct conf {
	int nns;
	int fam[MAXNS];			/* 4 or 6 */
	unsigned char ns[MAXNS][16];
	int nsearch;
	char search[MAXSEARCH][128];
};

static void
conf_load(struct conf *c)
{
	char *b = slurp(resolv_path), *p;

	c->nns = 0; c->nsearch = 0;
	for (p = b; p && *p; ) {
		char *e = p, *w;

		while (*e && *e != '\n') e++;
		if (*e) *e++ = 0;
		while (*p == ' ' || *p == '\t') p++;
		if (prefix(p, "nameserver") && (p[10] == ' ' || p[10] == '\t')) {
			w = p + 10;
			while (*w == ' ' || *w == '\t') w++;
			if (c->nns < MAXNS) {
				if (parse_ip4(w, c->ns[c->nns])) c->fam[c->nns++] = 4;
				else if (parse_ip6(w, c->ns[c->nns])) c->fam[c->nns++] = 6;
			}
		} else if ((prefix(p, "search") || prefix(p, "domain")) && (p[6] == ' ' || p[6] == '\t')) {
			w = p + 6;
			c->nsearch = 0;			/* the last search / domain line wins, as the system's resolver */
			for (;;) {
				char *s;
				int k = 0;

				while (*w == ' ' || *w == '\t') w++;
				if (*w == 0 || *w == '#' || *w == ';') break;
				s = w;
				while (*w && *w != ' ' && *w != '\t') w++;
				k = (int)(w - s);
				if (c->nsearch < MAXSEARCH && k < 127 && k > 0) {
					int i;

					for (i = 0; i < k; i++) c->search[c->nsearch][i] = s[i];
					c->search[c->nsearch][k] = 0;
					c->nsearch++;
				}
				if (p[0] == 'd') break;		/* "domain" has one name */
			}
		}
		p = e;
	}
	if (c->nns == 0) { c->nns = 1; c->fam[0] = 4; c->ns[0][0] = 127; c->ns[0][1] = 0; c->ns[0][2] = 0; c->ns[0][3] = 1; }
	free(b);
}

/* ---- the DNS message ---- */

static int
enc_query(unsigned char *m, unsigned int id, const char *name, int type)
{
	int p = 12, n = (int)slen(name), i, start;

	m[0] = (unsigned char)(id >> 8); m[1] = (unsigned char)id;
	m[2] = 0x01; m[3] = 0;						/* RD */
	m[4] = 0; m[5] = 1; m[6] = m[7] = m[8] = m[9] = 0; m[10] = 0; m[11] = 1;	/* one question, one additional (EDNS0 OPT) */
	if (n > 0 && name[n - 1] == '.') n--;
	i = 0;
	while (i < n) {
		start = i;
		while (i < n && name[i] != '.') i++;
		if (i - start == 0 || i - start > 63 || p + (i - start) + 1 > 480) return (-1);
		m[p++] = (unsigned char)(i - start);
		while (start < i) m[p++] = (unsigned char)name[start++];
		if (i < n) i++;
	}
	m[p++] = 0;
	m[p++] = (unsigned char)(type >> 8); m[p++] = (unsigned char)type;
	m[p++] = 0; m[p++] = 1;						/* class IN */
	m[p++] = 0; m[p++] = 0; m[p++] = 41; m[p++] = 0x04; m[p++] = 0xd0;	/* OPT: root name, type 41, UDP size 1232 */
	m[p++] = 0; m[p++] = 0; m[p++] = 0; m[p++] = 0; m[p++] = 0; m[p++] = 0;
	return (p);
}

/* the name at pos as "a.b." (the root as "."); returns the position after it in place, or -1 */
static int
dn_expand(const unsigned char *m, int ml, int pos, char *o, int os)
{
	int n = 0, end = -1, hops = 0, l, i;

	for (;;) {
		if (pos >= ml) return (-1);
		l = m[pos];
		if (l == 0) { pos++; if (end < 0) end = pos; break; }
		if ((l & 0xc0) == 0xc0) {
			if (pos + 1 >= ml) return (-1);
			if (end < 0) end = pos + 2;
			pos = ((l & 0x3f) << 8) | m[pos + 1];
			if (++hops > 20) return (-1);
			continue;
		}
		if (l > 63 || pos + 1 + l > ml || n + l + 2 > os) return (-1);
		for (i = 0; i < l; i++) o[n++] = (char)m[pos + 1 + i];
		o[n++] = '.';
		pos += 1 + l;
	}
	if (n == 0) o[n++] = '.';
	o[n] = 0;
	return (end);
}

struct rr { int type, off, len; char owner[NAMELEN]; };

/* an answer of DNS for the query in r: the CNAME chain from the name asked, then the records of the type */
static void
parse_resp(const unsigned char *m, int ml, struct qres *r, const char *qname)
{
	struct rr *rrs = malloc(sizeof(struct rr) * 48);
	int an, qd, p = 12, nrr = 0, i, hop, flags;
	char cur[NAMELEN], tmp[NAMELEN];

	if (rrs == 0 || ml < 12) { free(rrs); return; }
	flags = (m[2] << 8) | m[3];
	r->answered = 1;
	r->rcode = flags & 15;
	qd = (m[4] << 8) | m[5];
	an = (m[6] << 8) | m[7];
	for (i = 0; i < qd; i++) { if ((p = dn_expand(m, ml, p, tmp, sizeof(tmp))) < 0) goto done; p += 4; }
	for (i = 0; i < an && nrr < 48; i++) {
		int rl;

		if ((p = dn_expand(m, ml, p, rrs[nrr].owner, NAMELEN)) < 0 || p + 10 > ml) break;
		rrs[nrr].type = (m[p] << 8) | m[p + 1];
		rl = (m[p + 8] << 8) | m[p + 9];
		rrs[nrr].off = p + 10; rrs[nrr].len = rl;
		p += 10 + rl;
		if (p > ml) break;
		nrr++;
	}
	with_dot(cur, qname);
	for (hop = 0; hop < MAXCN; hop++) {
		int found = 0;

		for (i = 0; i < nrr; i++) {
			if (rrs[i].type != 5 || !ieq(rrs[i].owner, cur)) continue;
			if (dn_expand(m, ml, rrs[i].off, tmp, sizeof(tmp)) < 0) continue;
			scopy(r->cn[r->ncn++], tmp, NAMELEN);
			scopy(cur, tmp, NAMELEN);
			found = 1;
			break;
		}
		if (!found) break;
	}
	scopy(r->final, cur, NAMELEN);
	for (i = 0; i < nrr && r->n < MAXANS; i++) {
		int k;

		if (rrs[i].type != r->type || !ieq(rrs[i].owner, cur)) continue;
		if ((r->type == 1 && rrs[i].len != 4) || (r->type == 28 && rrs[i].len != 16) || rrs[i].len > MAXRD) continue;
		for (k = 0; k < rrs[i].len; k++) r->d[r->n][k] = m[rrs[i].off + k];
		r->len[r->n++] = rrs[i].len;
	}
done:
	free(rrs);
}

static void
sockaddr_of(const struct conf *c, int i, unsigned char *sa, unsigned int *len)
{
	int k;

	for (k = 0; k < 28; k++) sa[k] = 0;
	if (c->fam[i] == 4) { sa[0] = 16; sa[1] = 2; sa[2] = 0; sa[3] = 53; for (k = 0; k < 4; k++) sa[4 + k] = c->ns[i][k]; *len = 16; }
	else { sa[0] = 28; sa[1] = 30; sa[2] = 0; sa[3] = 53; for (k = 0; k < 16; k++) sa[8 + k] = c->ns[i][k]; *len = 28; }
}

/* the queries names[i] / types[i], all at once to each server in turn, two tries each, 2 s a wait */
static void
dns_multi(const struct conf *c, char names[][NAMELEN], int nt, struct qres *res)
{
	unsigned char qbuf[512], rbuf[1500], sa[28];
	unsigned int base = arc4random() & 0xfff0, salen;
	long tv[2] = { 2, 0 };
	int ns, attempt, i, left;

	for (ns = 0; ns < c->nns; ns++) {
		for (attempt = 0; attempt < 2; attempt++) {
			int s = socket(c->fam[ns] == 4 ? 2 : 30, 2, 0), got;

			if (s < 0) continue;
			sockaddr_of(c, ns, sa, &salen);
			setsockopt(s, 0xffff, 0x1006, tv, 16);		/* SO_RCVTIMEO */
			if (connect(s, sa, salen) != 0) { close(s); break; }
			left = 0;
			for (i = 0; i < nt; i++) {
				int n;

				if (res[i].answered) continue;
				left++;
				if ((n = enc_query(qbuf, base + i, names[i], res[i].type)) > 0) send(s, qbuf, n, 0);
			}
			while (left > 0 && (got = (int)recv(s, rbuf, sizeof(rbuf), 0)) >= 12) {
				unsigned int id = (rbuf[0] << 8) | rbuf[1];

				if (!(rbuf[2] & 0x80) || id < base || id >= base + nt || res[id - base].answered) continue;
				parse_resp(rbuf, got, &res[id - base], names[id - base]);
				left--;
			}
			close(s);
			if (left == 0) return;
		}
	}
}

/* ---- /etc/hosts and the names that are known without DNS ---- */

static void
add_ans(struct qres *r, const unsigned char *a, int len)
{
	int k;

	if (r->n >= MAXANS) return;
	for (k = 0; k < len; k++) r->d[r->n][k] = a[k];
	r->len[r->n++] = len;
}

/* addresses of host in the hosts file: into the A and AAAA results (res[ia], res[i6], -1 = not asked); returns whether the name is there */
static int
hosts_lookup(const char *host, struct qres *r4, struct qres *r6)
{
	char *b = slurp(hosts_path), *p;
	int found = 0;

	for (p = b; p && *p; ) {
		char *e = p, *w, *tok[16];
		int nt = 0, i;
		unsigned char a[16];

		while (*e && *e != '\n') e++;
		if (*e) *e++ = 0;
		for (w = p; *w && *w != '#'; ) {		/* tokens */
			while (*w == ' ' || *w == '\t' || *w == '\r') w++;
			if (*w == 0 || *w == '#') break;
			if (nt < 16) tok[nt++] = w;
			while (*w && *w != ' ' && *w != '\t' && *w != '\r' && *w != '#') w++;
			if (*w == '#') { *w = 0; break; }
			if (*w) *w++ = 0;
		}
		for (i = 1; i < nt; i++) {
			if (!ieq(tok[i], host)) continue;
			if (parse_ip4(tok[0], a)) { if (r4) add_ans(r4, a, 4); found = 1; }
			else if (parse_ip6(tok[0], a)) { if (r6) add_ans(r6, a, 16); found = 1; }
			break;
		}
		p = e;
	}
	free(b);
	return (found);
}

#define NEG_QUERY_SUPPRESSED 3

/* the negative reason of a query that has no answer */
static void
set_neg(struct qres *r)
{
	if (r->n > 0 || r->neg != 0) return;
	if (!r->answered) r->neg = NEG_SERVER_ERROR;
	else if (r->rcode == 0) r->neg = NEG_NO_DATA;
	else if (r->rcode == 3) r->neg = NEG_NXDOMAIN;
	else r->neg = NEG_SERVER_ERROR;
}

/* ---- multicast names (.local) ----
 * The system's Bonjour daemon (/var/run/mDNSResponder: Apple's mDNSResponder, FreeBSD's package) answers them through the dns_sd calls of libSystem.  It does not answer this
 * host's own "<name>.local", which the Mac's daemon does: that name gets the addresses of the interfaces. */
typedef struct _DNSServiceRef_t *DNSServiceRef;
struct sa_hdr { unsigned char len, family; unsigned short port; unsigned int flow; unsigned char rest[16]; };
extern int DNSServiceGetAddrInfo(DNSServiceRef *ref, unsigned int flags, unsigned int ifindex, unsigned int protocol, const char *host,
    void (*cb)(DNSServiceRef, unsigned int, unsigned int, int, const char *, const struct sa_hdr *, unsigned int, void *), void *ctx);
extern int DNSServiceRefSockFD(DNSServiceRef ref);
extern int DNSServiceProcessResult(DNSServiceRef ref);
extern void DNSServiceRefDeallocate(DNSServiceRef ref);
struct pfd { int fd; short events, revents; };
extern int poll(struct pfd *f, unsigned int n, int ms);
struct ifa { struct ifa *next; char *name; unsigned int flags; struct sa_hdr *addr; };
extern int getifaddrs(struct ifa **out);
extern void freeifaddrs(struct ifa *p);
extern int gethostname(char *name, size_t len);
extern int getsockname(int s, void *addr, unsigned int *len);

struct mctx { struct qres *r4, *r6; int got4, got6; };

static void
addr_of(struct qres *r4, struct qres *r6, const struct sa_hdr *sa, unsigned int ifindex)
{
	/* sockaddr_in: the address is at byte 4; sockaddr_in6: at byte 8 */
	if (sa->family == 2 && r4) { add_ans(r4, (const unsigned char *)sa + 4, 4); r4->ifindex = ifindex; }
	else if (sa->family == 30 && r6) { add_ans(r6, (const unsigned char *)sa + 8, 16); r6->ifindex = ifindex; }
}

static void
local_cb(DNSServiceRef ref, unsigned int flags, unsigned int ifindex, int err, const char *host, const struct sa_hdr *sa, unsigned int ttl, void *ctx)
{
	struct mctx *m = ctx;

	(void)ref; (void)host; (void)ttl;
	if (sa == 0 || !(flags & kDNSServiceFlagsAdd)) return;
	if (err == 0) addr_of(m->r4, m->r6, sa, ifindex);
	if (sa->family == 2) m->got4 = 1;		/* an address, or the answer that there is none */
	else if (sa->family == 30) m->got6 = 1;
}

static void
own_addresses(const char *host, struct qres *r4, struct qres *r6)
{
	char me[NAMELEN];
	struct sa_hdr to = { sizeof(to), 2 /* AF_INET */, 0, 0, { 0 } }, from = { 0, 0, 0, 0, { 0 } };
	struct ifa *list = 0, *i;
	unsigned int len = 16;
	int k, fd;

	(void)r6;
	if (gethostname(me, sizeof(me) - 8) != 0) return;
	me[sizeof(me) - 8] = 0;
	for (k = 0; me[k] && me[k] != '.'; k++) ;
	scopy(me + k, ".local", 8);
	if (!ieq(host, me)) return;
	if (getifaddrs(&list) == 0) {
		for (i = list; i; i = i->next)
			if (i->addr && (i->flags & 0x1 /* IFF_UP */) && !(i->flags & 0x8 /* IFF_LOOPBACK */)) addr_of(r4, r6, i->addr, 0);
		freeifaddrs(list);
	}
	if (r4 == 0 || r4->n > 0) return;
	/* no interface list (darwinator has none): the source address of the route to the multicast group */
	to.port = 0xe914;			/* 5353 in network order */
	((unsigned char *)&to.flow)[0] = 224; ((unsigned char *)&to.flow)[1] = 0; ((unsigned char *)&to.flow)[2] = 0; ((unsigned char *)&to.flow)[3] = 251;
	if ((fd = socket(2, 2 /* SOCK_DGRAM */, 0)) < 0) return;
	to.len = 16;
	if (connect(fd, &to, 16) == 0 && getsockname(fd, &from, &len) == 0 && from.family == 2) add_ans(r4, (const unsigned char *)&from.flow, 4);
	close(fd);
}

static void
local_lookup(const char *host, struct qres *r4, struct qres *r6)
{
	struct mctx m = { r4, r6, r4 == 0, r6 == 0 };
	DNSServiceRef ref = 0;
	int ms;

	if (DNSServiceGetAddrInfo(&ref, 0, 0, (r4 ? kDNSServiceProtocol_IPv4 : 0) | (r6 ? kDNSServiceProtocol_IPv6 : 0), host, local_cb, &m) == 0) {
		struct pfd f = { DNSServiceRefSockFD(ref), 1 /* POLLIN */, 0 };

		for (ms = 0; ms < 3000 && !(m.got4 && m.got6); ) {
			if (poll(&f, 1, 100) > 0) { if (DNSServiceProcessResult(ref) != 0) break; }
			else { ms += 100; if (ms >= 1000 && ((r4 && r4->n > 0) || (r6 && r6->n > 0))) break; }	/* one family answered: a second for the other */
		}
		DNSServiceRefDeallocate(ref);
	}
	if ((r4 == 0 || r4->n == 0) && (r6 == 0 || r6->n == 0)) own_addresses(host, r4, r6);
}

/* every query of one getaddrinfo: res[] gets A, AAAA (as asked) and the scheme query; returns how many */
static int
resolve(const char *host, unsigned long protocols, const char *scheme, struct qres *res)
{
	int scheme_type = scheme == 0 ? 0 : (ieq(scheme, "_443._https") ? kDNSType_HTTPS : kDNSType_SVCB);
	int want4 = (protocols & kDNSServiceProtocol_IPv4) || !(protocols & kDNSServiceProtocol_IPv6);
	int want6 = (protocols & kDNSServiceProtocol_IPv6) || !(protocols & kDNSServiceProtocol_IPv4);
	struct qres *r4 = 0, *r6 = 0, *rs = 0;
	unsigned char a[16];
	int nres = 0, i, local = 0;
	struct conf *c;

	for (i = 0; i < 3; i++) { res[i].answered = 0; res[i].rcode = 0; res[i].n = 0; res[i].neg = 0; res[i].ifindex = 0; res[i].proto = 0; res[i].ncn = 0; res[i].final[0] = 0; }
	if (want4) { r4 = &res[nres++]; r4->type = kDNSServiceType_A; }
	if (want6) { r6 = &res[nres++]; r6->type = kDNSServiceType_AAAA; }
	if (scheme) { rs = &res[nres++]; rs->type = scheme_type; }
	for (i = 0; i < nres; i++) with_dot(res[i].final, host);

	/* a literal address is its own answer */
	if (parse_ip4(host, a) || parse_ip6(host, a)) {
		if (parse_ip4(host, a)) { if (r4) add_ans(r4, a, 4); }
		else if (r6) add_ans(r6, a, 16);
		for (i = 0; i < nres; i++) { res[i].answered = 1; set_neg(&res[i]); }
		return (nres);
	}
	/* localhost and *.localhost are answered by the host itself, on the loopback interface (LocalOnly, ifindex -1), as mDNSResponder does */
	if (ieq(host, "localhost") || ends_with(host, ".localhost")) {
		static const unsigned char lo4[4] = { 127, 0, 0, 1 }, lo6[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };

		if (r4) add_ans(r4, lo4, 4);
		if (r6) add_ans(r6, lo6, 16);
		local = 1;
	} else if (hosts_lookup(host, r4, r6)) local = 2;
	else if (ends_with(host, ".local")) {
		local_lookup(host, r4, r6);
		for (i = 0; i < nres; i++) if (res[i].n > 0 && (res[i].type == 1 || res[i].type == 28)) break;
		if (i == nres) return (0);		/* nobody answered: a multicast name has no "does not exist", the Mac's daemon sends no result (measured, test/xgai.c) */
		for (i = 0; i < nres; i++) {
			res[i].answered = res[i].n > 0 || res[i].type == kDNSType_HTTPS || res[i].type == kDNSType_SVCB;
			if (res[i].type == kDNSType_HTTPS || res[i].type == kDNSType_SVCB) res[i].neg = NEG_NO_DATA;
			set_neg(&res[i]);
		}
		return (nres);
	}
	if (local) {
		for (i = 0; i < nres; i++) {
			res[i].answered = 1;
			if (local == 1) res[i].ifindex = 0xffffffffu;
			if (res[i].type == kDNSType_HTTPS || res[i].type == kDNSType_SVCB) res[i].neg = local == 1 ? NEG_QUERY_SUPPRESSED : NEG_NO_DATA;
			set_neg(&res[i]);
		}
		return (nres);
	}

	/* DNS: the name as given; a single label first with each name of the search list */
	{
		char (*names)[NAMELEN] = malloc(NAMELEN * 3), (*cand)[NAMELEN] = malloc(NAMELEN * (MAXSEARCH + 1));
		int ncand = 0, k, found = 0, dotted = 0, j;

		c = malloc(sizeof(*c));
		if (c == 0 || names == 0 || cand == 0) { free(c); free(names); free(cand); return (nres); }
		conf_load(c);
		for (i = 0; host[i]; i++) if (host[i] == '.') dotted = 1;
		if (!dotted) {
			for (k = 0; k < c->nsearch; k++) {
				scopy(cand[ncand], host, 128);
				j = (int)slen(cand[ncand]); cand[ncand][j++] = '.';
				scopy(cand[ncand] + j, c->search[k], 128);
				ncand++;
			}
		}
		scopy(cand[ncand++], host, NAMELEN);
		for (k = 0; k < ncand && !found; k++) {
			for (i = 0; i < nres; i++) {
				res[i].n = 0; res[i].ncn = 0; res[i].answered = 0; res[i].rcode = 0;
				if (res[i].type == kDNSType_SVCB) {		/* "<scheme>.<name>", the SVCB name of a service other than HTTPS on 443 */
					scopy(names[i], scheme, 100);
					j = (int)slen(names[i]); names[i][j++] = '.';
					scopy(names[i] + j, cand[k], NAMELEN - j);
				} else scopy(names[i], cand[k], NAMELEN);
				with_dot(res[i].final, names[i]);
			}
			dns_multi(c, names, nres, res);
			for (i = 0; i < nres; i++) if (res[i].n > 0 && (res[i].type == 1 || res[i].type == 28)) found = 1;
		}
		free(names); free(cand);
	}
	for (i = 0; i < nres; i++) { res[i].proto = 1; set_neg(&res[i]); }
	free(c);
	return (nres);
}
