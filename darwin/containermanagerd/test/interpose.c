/* SPDX-License-Identifier: BSD-2-Clause
 * For mac.sh: the client's connections to com.apple.containermanagerd go to our daemon under its test name. */
#include <string.h>
#include <xpc/xpc.h>

static xpc_connection_t
renamed(const char *name, dispatch_queue_t queue, uint64_t flags)
{
	if (strcmp(name, "com.apple.containermanagerd") == 0) name = "org.pearos.test.containermanagerd";
	return xpc_connection_create_mach_service(name, queue, flags);
}

__attribute__((used, section("__DATA,__interpose"))) static struct { const void *new, *old; } interpose = {
	(void *)renamed, (void *)xpc_connection_create_mach_service
};
