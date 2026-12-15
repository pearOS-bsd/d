/* SPDX-License-Identifier: BSD-2-Clause */
/* gai NAME...: how a Mac program resolves a name through its libSystem: getaddrinfo, then DNSServiceGetAddrInfo (the call Network.framework and CFNetwork build on). */
#include <stdint.h>
extern int printf(const char *, ...);
extern int fflush(void *);
extern int poll(void *, unsigned, int);
struct addrinfo { int flags, family, socktype, protocol; uint32_t addrlen; char *canonname; unsigned char *addr; struct addrinfo *next; };
extern int getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **);
extern const char *gai_strerror(int);
typedef void *DNSServiceRef;
typedef void (*AddrReply)(DNSServiceRef, uint32_t, uint32_t, int32_t, const char *, const unsigned char *, uint32_t, void *);
extern int32_t DNSServiceGetAddrInfo(DNSServiceRef *, uint32_t, uint32_t, uint32_t, const char *, AddrReply, void *);
extern int DNSServiceRefSockFD(DNSServiceRef);
extern int32_t DNSServiceProcessResult(DNSServiceRef);
extern void DNSServiceRefDeallocate(DNSServiceRef);
static int got;

static void
show(const char *how, const unsigned char *sa)
{
	if (sa[1] == 2 /* AF_INET */)
		printf("%s: %d.%d.%d.%d\n", how, sa[4], sa[5], sa[6], sa[7]);
	else
		printf("%s: family %d\n", how, sa[1]);
}

static void
on_addr(DNSServiceRef r, uint32_t flags, uint32_t ifi, int32_t err, const char *host, const unsigned char *sa, uint32_t ttl, void *ctx)
{
	(void)r; (void)flags; (void)ifi; (void)ttl; (void)ctx; (void)host;
	if (err)
		printf("DNSServiceGetAddrInfo: error %d\n", err);
	else
		show("DNSServiceGetAddrInfo", sa), got = 1;
}

int
main(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) {
		struct addrinfo hints = { 0, 2, 1, 0, 0, 0, 0, 0 }, *res = 0;
		DNSServiceRef ref = 0;
		int e = getaddrinfo(argv[i], 0, &hints, &res);

		printf("== %s\n", argv[i]);
		if (e)
			printf("getaddrinfo: %s\n", gai_strerror(e));
		else
			show("getaddrinfo", res->addr);
		fflush(0);
		got = 0;
		e = DNSServiceGetAddrInfo(&ref, 0, 0, 1 /* IPv4 */, argv[i], on_addr, 0);
		if (e) {
			printf("DNSServiceGetAddrInfo: call %d\n", e);
			continue;
		}
		struct { int fd; short events, revents; } p = { DNSServiceRefSockFD(ref), 1, 0 };
		for (int k = 0; k < 25 && !got; k++)
			if (poll(&p, 1, 200) > 0 && DNSServiceProcessResult(ref))
				break;
		if (!got)
			printf("DNSServiceGetAddrInfo: no answer\n");
		DNSServiceRefDeallocate(ref);
		fflush(0);
	}
	return 0;
}
