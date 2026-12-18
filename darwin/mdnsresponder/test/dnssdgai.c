/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * dnssdgai: Apple's client of com.apple.dnssd.service, the dnssd_getaddrinfo_*() SPI of libdns_services (what nw_resolver, CFNetwork
 * and WebKit's Networking process use), run as a plain program.  It prints every result it gets, so the same program shows what the
 * real mDNSResponder of a Mac answers and what our mdnsresponder answers.
 *
 *   dnssdgai HOSTNAME [PROTOCOLS [SERVICE_SCHEME [SECONDS]]]
 *   PROTOCOLS: 0 both, 1 IPv4, 2 IPv6 (kDNSServiceProtocol_*);  SERVICE_SCHEME: "_443._https" asks for the HTTPS record too; "-" = none
 * Output lines:  result type=T host=H actual=A addr=ADDR ifindex=N proto=P neg=R cnames=[...]   (T: the dnssd_getaddrinfo_result_type_t)
 *                event E error ERR        (E: dnssd_event_t: 1 error, 2 remove all, 3 invalidated)  /  done
 * No SDK: only libSystem (libSystem.tbd), libdns_services is dlopen'ed from the dyld cache.
 */
typedef unsigned long size_t;
extern void *dlopen(const char *path, int mode);
extern void *dlsym(void *h, const char *name);
extern int printf(const char *fmt, ...);
extern int fflush(void *f);
extern unsigned int sleep(unsigned int s);
extern void exit(int c);
extern void *dispatch_queue_create(const char *label, void *attr);
extern long atol(const char *s);
extern int strcmp(const char *a, const char *b);

typedef void *obj;
static obj (*f_create)(void);
static void (*f_queue)(obj, void *), (*f_host)(obj, const char *), (*f_proto)(obj, unsigned int), (*f_scheme)(obj, const char *);
static void (*f_flags)(obj, unsigned int), (*f_ifidx)(obj, unsigned int);
static void (*f_rh)(obj, void (^)(obj *, size_t)), (*f_eh)(obj, void (^)(int, int)), (*f_act)(obj), (*f_inv)(obj);
static int (*f_type)(obj), (*f_neg)(obj), (*f_rproto)(obj);
static const char *(*f_hostname)(obj), *(*f_actual)(obj);
static const unsigned char *(*f_addr)(obj);
static unsigned int (*f_ifx)(obj);
static obj (*f_cnames)(obj);
static size_t (*f_ccount)(obj);
static const char *(*f_cname)(obj, size_t);

static unsigned int (*f_sprio)(obj), (*f_sport)(obj);
static const char *(*f_sname)(obj);
static int (*f_svalid)(obj);
static const void *(*f_ech)(obj, size_t *);
static void (*f_alpn)(obj, _Bool (^)(const char *)), (*f_hints)(obj, _Bool (^)(const unsigned char *));

static void *
sym(void *h, const char *n)
{
	void *p = dlsym(h, n);

	if (!p) { printf("missing %s\n", n); exit(2); }
	return (p);
}

static void
addr(const unsigned char *sa, char *b)
{
	static const char hex[] = "0123456789abcdef";
	int i, n = 0;

	b[0] = 0;
	if (sa == 0) { b[0] = '-'; b[1] = 0; return; }
	if (sa[1] == 2) {
		for (i = 0; i < 4; i++) {
			int v = sa[4 + i];

			if (v >= 100) b[n++] = '0' + v / 100;
			if (v >= 10) b[n++] = '0' + (v / 10) % 10;
			b[n++] = '0' + v % 10;
			if (i < 3) b[n++] = '.';
		}
	} else if (sa[1] == 30) {
		for (i = 0; i < 16; i++) {
			b[n++] = hex[sa[8 + i] >> 4]; b[n++] = hex[sa[8 + i] & 15];
			if (i & 1 && i < 15) b[n++] = ':';
		}
	} else { b[n++] = '?'; }
	b[n] = 0;
}

int
main(int argc, char **argv)
{
	void *h = dlopen("/usr/lib/libdns_services.dylib", 2);
	obj g;
	void *q;
	int secs = argc > 4 ? (int)atol(argv[4]) : 5;

	if (argc < 2) { printf("usage: dnssdgai HOSTNAME [PROTOCOLS [SERVICE_SCHEME [SECONDS]]]\n"); return (1); }
	if (!h) { printf("no libdns_services\n"); return (1); }
	f_create = sym(h, "dnssd_getaddrinfo_create"); f_queue = sym(h, "dnssd_getaddrinfo_set_queue"); f_host = sym(h, "dnssd_getaddrinfo_set_hostname");
	f_flags = sym(h, "dnssd_getaddrinfo_set_flags"); f_ifidx = sym(h, "dnssd_getaddrinfo_set_interface_index");
	f_proto = sym(h, "dnssd_getaddrinfo_set_protocols"); f_scheme = sym(h, "dnssd_getaddrinfo_set_service_scheme");
	f_rh = sym(h, "dnssd_getaddrinfo_set_result_handler"); f_eh = sym(h, "dnssd_getaddrinfo_set_event_handler");
	f_act = sym(h, "dnssd_getaddrinfo_activate"); f_inv = sym(h, "dnssd_getaddrinfo_invalidate");
	f_type = sym(h, "dnssd_getaddrinfo_result_get_type"); f_neg = sym(h, "dnssd_getaddrinfo_result_get_negative_reason");
	f_rproto = sym(h, "dnssd_getaddrinfo_result_get_protocol"); f_hostname = sym(h, "dnssd_getaddrinfo_result_get_hostname");
	f_actual = sym(h, "dnssd_getaddrinfo_result_get_actual_hostname"); f_addr = sym(h, "dnssd_getaddrinfo_result_get_address");
	f_ifx = sym(h, "dnssd_getaddrinfo_result_get_interface_index"); f_cnames = sym(h, "dnssd_getaddrinfo_result_get_cnames");
	f_ccount = sym(h, "dnssd_cname_array_get_count"); f_cname = sym(h, "dnssd_cname_array_get_cname");
	f_sprio = dlsym(h, "dnssd_getaddrinfo_result_get_service_priority"); f_sport = dlsym(h, "dnssd_getaddrinfo_result_get_service_port");
	f_sname = dlsym(h, "dnssd_getaddrinfo_result_get_service_name"); f_svalid = dlsym(h, "dnssd_getaddrinfo_result_service_is_valid");
	f_ech = dlsym(h, "dnssd_getaddrinfo_result_get_ech_config");
	f_alpn = dlsym(h, "dnssd_getaddrinfo_result_enumerate_alpn_values"); f_hints = dlsym(h, "dnssd_getaddrinfo_result_enumerate_service_address_hints");
	q = dispatch_queue_create("dnssdgai", 0);
	g = f_create();
	f_queue(g, q);
	f_host(g, argv[1]);
	/* the daemon refuses (BadParam) a request without flags, interface_index and protocols: a caller sets them, as WebKit does */
	f_flags(g, 0);
	f_ifidx(g, 0);
	f_proto(g, argc > 2 ? (unsigned int)atol(argv[2]) : 0);
	if (argc > 3 && strcmp(argv[3], "-") != 0) f_scheme(g, argv[3]);
	f_rh(g, ^(obj *res, size_t n) {
		size_t i;

		for (i = 0; i < n; i++) {
			char a[64];
			obj cn = f_cnames(res[i]);
			size_t k, nc = cn ? f_ccount(cn) : 0;

			addr(f_addr(res[i]), a);
			printf("result type=%d host=%s actual=%s addr=%s ifindex=%u proto=%d neg=%d cnames=[", f_type(res[i]), f_hostname(res[i]),
			    f_actual(res[i]) ? f_actual(res[i]) : "-", a, f_ifx(res[i]), f_rproto(res[i]), f_neg(res[i]));
			for (k = 0; k < nc; k++) printf("%s%s", k ? "," : "", f_cname(cn, k));
			printf("]\n");
			if (f_type(res[i]) == 5 && f_sprio) {		/* a service binding (HTTPS): what Network.framework reads from it */
				const void *ech; size_t esz = 0;
				const char *sn;

				ech = f_ech(res[i], &esz); sn = f_sname(res[i]);

				printf("  svcb valid=%d priority=%u port=%u name=%s ech=%ld bytes\n", f_svalid(res[i]), (unsigned)f_sprio(res[i]), (unsigned)f_sport(res[i]),
				    sn ? (*sn ? sn : "(root)") : "-", ech ? (long)esz : 0L);
				fflush(0);
				f_alpn(res[i], ^_Bool(const char *v) { printf("  alpn %s\n", v); return (1); });
				f_hints(res[i], ^_Bool(const unsigned char *sa) { char hb[64]; addr(sa, hb); printf("  hint %s\n", hb); return (1); });
			}
		}
		fflush(0);
	});
	f_eh(g, ^(int ev, int err) { printf("event %d error %d\n", ev, err); fflush(0); });
	f_act(g);
	sleep((unsigned int)secs);
	f_inv(g);
	sleep(1);
	printf("done\n");
	fflush(0);
	exit(0);
	return (0);
}
