/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 * Test tool: DYLD_INSERT_LIBRARIES interposer that sends the connections of UserNotifications.framework to com.apple.usernotifications.listener to the Mach service
 * named in $UN_REDIRECT, so that Apple's client talks to our server while Apple's usernoted keeps its own name.
 * Build on a Mac: clang -dynamiclib -o rd.dylib rd.c */
#include <xpc/xpc.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#define INTERPOSE(r,x) __attribute__((used)) static struct{const void*a;const void*b;} _ip_##x __attribute__((section("__DATA,__interpose"))) = {(const void*)(unsigned long)&x,(const void*)(unsigned long)&r}
static xpc_connection_t my_create(const char *name, dispatch_queue_t q, uint64_t flags)
{
	const char *to = getenv("UN_REDIRECT");
	if (getenv("UN_REDIRECT_LOG")) fprintf(stderr, "rd: create_mach_service %s\n", name ? name : "(null)");
	if (to && name && !strcmp(name, "com.apple.usernotifications.listener")) name = to;
	return xpc_connection_create_mach_service(name, q, flags);
}
INTERPOSE(xpc_connection_create_mach_service, my_create);
