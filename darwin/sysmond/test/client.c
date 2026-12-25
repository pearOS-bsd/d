// The request of libsysmon on the wire, to any service name: client SERVICE PID  -> the row of PID (Apple's sysmond and ours must print the same)
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <xpc/xpc.h>

int main(int argc, char **argv)
{
	if (argc != 3) return 2;
	long long pid = atoll(argv[2]);
	static const int attributes[] = { 1, 4, 5, 6, 8, 9, 12, 15, 17, 20, 44 };
	unsigned char bitmap[10] = { 0 };
	for (size_t a = 0; a < sizeof attributes / sizeof *attributes; a++) bitmap[attributes[a] / 8] |= 1 << (attributes[a] % 8);
	xpc_connection_t c = xpc_connection_create_mach_service(argv[1], dispatch_queue_create("client", NULL), 0);
	xpc_connection_set_event_handler(c, ^(xpc_object_t event) {
		if (xpc_get_type(event) != XPC_TYPE_DICTIONARY) { fprintf(stderr, "%s\n", xpc_dictionary_get_string(event, XPC_ERROR_KEY_DESCRIPTION)); exit(1); }
		size_t length = 0;
		const unsigned char *header = xpc_dictionary_get_data(event, "Header", &length);
		xpc_object_t table = xpc_dictionary_get_value(event, "Table");
		if (!header || !table) exit(3);
		printf("header");
		for (size_t i = 0; i < length; i++) printf(" %02x", header[i]);
		printf("\n");
		int index = -1;		/* place of the pid (attribute 4) in a row */
		for (int a = 0, n = 0; a <= 4; a++) if (header[a / 8] & (1 << (a % 8))) { if (a == 4) index = n; n++; }
		for (size_t r = 0; r < xpc_array_get_count(table); r++) {
			xpc_object_t row = xpc_array_get_value(table, r);
			if (xpc_int64_get_value(xpc_array_get_value(row, index)) != pid && xpc_uint64_get_value(xpc_array_get_value(row, index)) != (unsigned long long)pid) continue;
			for (size_t i = 1; i < xpc_array_get_count(row); i++) {		/* 0: the flags, they follow the state of the moment */
				char *d = xpc_copy_description(xpc_array_get_value(row, i));
				char *p = d;		/* without the addresses */
				for (char *q = d; *q; q++) if (!(q[0] == '0' && q[1] == 'x')) *p++ = *q; else { q++; while (q[1] && ((q[1] >= '0' && q[1] <= '9') || (q[1] >= 'a' && q[1] <= 'f'))) q++; }
				*p = 0;
				printf("%zu %s\n", i, d);
				free(d);
			}
			exit(0);
		}
		exit(4);
	});
	xpc_connection_resume(c);
	xpc_object_t request = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_uint64(request, "Type", 1);
	xpc_dictionary_set_data(request, "Attributes", bitmap, sizeof bitmap);
	xpc_dictionary_set_uint64(request, "Flags", 0);
	xpc_connection_send_message(c, request);
	sleep(10);
	return 5;
}
