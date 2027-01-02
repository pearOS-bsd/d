// SPDX-License-Identifier: BSD-2-Clause
// probe: first version, counts what the clients send
#include "internal.h"
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <stdio.h>
#include <unistd.h>

// Xcode generates these for libfirehose_server.a
unsigned char __libfirehose_serverVersionString[] = "@(#)PROGRAM:libfirehose_server  PROJECT:libdispatch-1542.100.32\n";
double __libfirehose_serverVersionNumber = 1542.100;

int main(void)
{
	mach_port_t port = MACH_PORT_NULL;
	kern_return_t kr = bootstrap_check_in(bootstrap_port, "com.apple.logd", &port);
	if (kr) { fprintf(stderr, "logd: check in %d\n", kr); return 1; }
	firehose_server_init(port, ^(firehose_client_t fc, firehose_event_t ev, firehose_chunk_t c, firehose_chunk_pos_u pos) {
		pid_t pid = 0;
		if (ev == FIREHOSE_EVENT_IO_BUFFER_RECEIVED || ev == FIREHOSE_EVENT_MEM_BUFFER_RECEIVED) {
			firehose_client_get_unique_pid(fc, &pid);
			fprintf(stderr, "logd: chunk pid %d stream %u used %u tp %llx\n", pid, pos.fcp_stream, pos.fcp_next_entry_offs,
				*(unsigned long long *)c->fc_data);
		} else if (ev == FIREHOSE_EVENT_CLIENT_CONNECTED || ev == FIREHOSE_EVENT_CLIENT_DIED) {
			firehose_client_get_unique_pid(fc, &pid);
			fprintf(stderr, "logd: event %lu pid %d\n", ev, pid);
		}
	});
	firehose_server_resume();
	dispatch_main();
}
