/* SPDX-License-Identifier: BSD-2-Clause.  Test only (DYLD_INSERT_LIBRARIES): the framework's connection to com.apple.system.opendirectoryd.api goes to the service OD_API instead. */
#include <xpc/xpc.h>
#include <stdlib.h>
#include <string.h>
static xpc_connection_t
my_connect(const char *name, dispatch_queue_t q, uint64_t flags)
{
	const char *to = getenv("OD_API");

	if (to && !strcmp(name, "com.apple.system.opendirectoryd.api")) name = to;
	return xpc_connection_create_mach_service(name, q, flags);
}
__attribute__((used)) static struct { const void *r, *o; } interpose __attribute__((section("__DATA,__interpose"))) = { (const void *)my_connect, (const void *)xpc_connection_create_mach_service };
