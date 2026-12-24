/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * pboard for pearOS: the pasteboard server (Mach service com.apple.pasteboard.1) of CoreFoundation's CFPasteboard, the daemon behind NSPasteboard,
 * copy and paste, drag and drop and the Services menu.  The protocol core is pbcore.c; this file is the listener.
 *   pboard [-v] [name=SERVICE]        (name= serves another Mach name, for tests next to Apple's pboard)
 * Job: launchd/com.pearos.pboard.plist (label com.apple.pboard, same Mach name as Apple's job). */
#include "pbcore.h"

typedef unsigned long size_t;
typedef void *dq;
extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern xpc_object_t xpc_connection_create_mach_service(const char *name, dq q, unsigned long flags);
extern void xpc_connection_set_target_queue(xpc_object_t c, dq q);
extern void xpc_connection_resume(xpc_object_t c);
extern xpc_object_t xpc_retain(xpc_object_t o);
extern void *xpc_get_type(xpc_object_t o);
extern char _xpc_type_dictionary;
extern char _xpc_type_connection;
extern dq dispatch_queue_create(const char *label, void *attr);
extern void dispatch_main(void);
extern int dprintf(int fd, const char *fmt, ...);

#define XPC_CONNECTION_MACH_SERVICE_LISTENER 1

extern void xpc_connection_send_message_with_reply(xpc_object_t c, xpc_object_t m, dq q, void (^h)(xpc_object_t));
static dq server_queue;

void
pb_ask_peer(xpc_object_t conn, xpc_object_t msg, void (*done)(void *, xpc_object_t), void *ctx)
{
	xpc_connection_send_message_with_reply(conn, msg, server_queue, ^(xpc_object_t r) { done(ctx, r); });
}

int
main(int argc, char **argv)
{
	const char *name = "com.apple.pasteboard.1";
	dq q = dispatch_queue_create("__CFPasteboardServerQueue", 0);	/* one queue: the store needs no locks */
	xpc_object_t l;
	int i;

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (a[0] == '-' && a[1] == 'v') pb_set_verbose(1);
		else if (a[0] == 'n' && a[1] == 'a' && a[2] == 'm' && a[3] == 'e' && a[4] == '=') name = a + 5;
	}
	server_queue = q;
	l = xpc_connection_create_mach_service(name, q, XPC_CONNECTION_MACH_SERVICE_LISTENER);
	xpc_connection_set_event_handler(l, ^(xpc_object_t c) {
		if (xpc_get_type(c) != &_xpc_type_connection) return;
		xpc_retain(c);
		pb_client_new(c);
		xpc_connection_set_target_queue(c, q);
		xpc_connection_set_event_handler(c, ^(xpc_object_t m) {
			if (xpc_get_type(m) == &_xpc_type_dictionary) pb_client_message(c, m);
			else pb_client_gone(c);		/* an error object: the peer is gone */
		});
		xpc_connection_resume(c);
	});
	xpc_connection_resume(l);
	dprintf(2, "pboard: serving %s\n", name);
	dispatch_main();
	return 0;
}
