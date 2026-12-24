/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 * The XPC getaddrinfo request of libdns_services sent by hand to a named service, so that our mdnsresponder can be compared with Apple's on a Mac next to it
 * (interposing does not reach the dlopen'ed library of dnssdgai).  clang xgai.c -o xgai;  ./xgai SERVICE HOSTNAME [SECONDS] */
#include <xpc/xpc.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
int main(int argc, char **argv) {
	if (argc < 3) return 2;
	xpc_connection_t c = xpc_connection_create_mach_service(argv[1], 0, 0);
	xpc_connection_set_event_handler(c, ^(xpc_object_t m) {
		xpc_object_t res = xpc_get_type(m) == XPC_TYPE_DICTIONARY ? xpc_dictionary_get_value(m, "results") : 0;
		if (!res) return;
		for (size_t i = 0; i < xpc_array_get_count(res); i++) {
			xpc_object_t r = xpc_array_get_value(res, i);
			size_t n = 0; const void *d = xpc_dictionary_get_data(r, "rdata", &n); char a[64] = "-";
			if (n == 4) inet_ntop(AF_INET, d, a, sizeof a); else if (n == 16) inet_ntop(AF_INET6, d, a, sizeof a);
			printf("result err=%lld type=%llu name=%s addr=%s\n", xpc_dictionary_get_int64(r, "error"), xpc_dictionary_get_uint64(r, "rtype"), xpc_dictionary_get_string(r, "rname"), a);
		}
		fflush(stdout);
	});
	xpc_connection_resume(c);
	xpc_object_t p = xpc_dictionary_create(0, 0, 0), m = xpc_dictionary_create(0, 0, 0);
	xpc_dictionary_set_string(p, "hostname", argv[2]); xpc_dictionary_set_uint64(p, "flags", 0x1000 /* ReturnIntermediates */); xpc_dictionary_set_uint64(p, "interface_index", 0); xpc_dictionary_set_uint64(p, "protocols", 3);
	xpc_dictionary_set_string(m, "command", "getaddrinfo"); xpc_dictionary_set_uint64(m, "id", 1); xpc_dictionary_set_value(m, "params", p);
	xpc_object_t rep = xpc_connection_send_message_with_reply_sync(c, m);
	printf("reply error=%lld\n", xpc_dictionary_get_int64(rep, "error"));
	sleep(argc > 3 ? atoi(argv[3]) : 4);
	return 0;
}
