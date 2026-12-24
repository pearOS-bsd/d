/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * The protocol core of pearOS' pboard: the pasteboard server of CoreFoundation (CFPasteboard), wire compatible with Apple's /usr/libexec/pboard of
 * macOS 26.7.2.  No Apple header; the XPC calls are declared by hand (the same ones the daemon and the tests link: libxpc, or test/mock_xpc.c).
 * Evidence for every message and key: docs/development/DESKTOP-SERVICES.md "Pasteboard". */
#ifndef PBCORE_H
#define PBCORE_H
typedef void *xpc_object_t;

/* one peer connection (a client process); the daemon makes one per accepted connection */
void pb_client_new(xpc_object_t conn);
/* a dictionary message from the peer: handles it (replies through xpc_dictionary_create_reply) */
void pb_client_message(xpc_object_t conn, xpc_object_t msg);
/* the peer went away (error / invalidation event) */
void pb_client_gone(xpc_object_t conn);
void pb_set_verbose(int v);
/* given by the program that links the core: send `msg` on `conn` expecting a reply, on the server's queue; done(ctx, reply) gets the reply
 * dictionary, or an XPC error object when the peer dropped the message or went away */
void pb_ask_peer(xpc_object_t conn, xpc_object_t msg, void (*done)(void *ctx, xpc_object_t reply), void *ctx);
/* test aid: number of stores / entries of the store `name` in its current generation (-1: no such store) */
int pb_debug_entries(const char *name);
#endif
