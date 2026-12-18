/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * gai HOSTNAME [FAMILY]: getaddrinfo of the system library (libinfo of the dyld cache), the call mdnsresponder makes for a client.
 * Prints the return code and every address; FAMILY 0 (default), 2 (IPv4) or 30 (IPv6).
 */
extern int printf(const char *fmt, ...);
extern int getaddrinfo(const char *host, const char *serv, const void *hints, void **res);
extern long atol(const char *s);

struct addrinfo {
	int ai_flags, ai_family, ai_socktype, ai_protocol;
	unsigned int ai_addrlen;
	char *ai_canonname;
	unsigned char *ai_addr;
	struct addrinfo *ai_next;
};

int
main(int argc, char **argv)
{
	struct addrinfo h = { 2, 0, 1, 0, 0, 0, 0, 0 }, *r = 0, *a;
	int rc, i;

	if (argc < 2) return (1);
	if (argc > 2) h.ai_family = (int)atol(argv[2]);
	rc = getaddrinfo(argv[1], 0, &h, (void **)&r);
	printf("getaddrinfo(%s) = %d\n", argv[1], rc);
	for (a = r; rc == 0 && a; a = a->ai_next) {
		printf("  family %d canon %s addr", a->ai_family, a->ai_canonname ? a->ai_canonname : "-");
		for (i = 0; i < (int)a->ai_addrlen; i++) printf(" %02x", a->ai_addr[i]);
		printf("\n");
	}
	return (0);
}
