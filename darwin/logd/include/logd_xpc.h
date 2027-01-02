// SPDX-License-Identifier: BSD-2-Clause
// the XPC calls logd uses (no SDK header in the build tree; as the other daemons of d declare them)
#include <stdint.h>
typedef void *xpc_object_t, *xpc_connection_t, *xpc_type_t;
extern const struct _xpc_type_s _xpc_type_connection, _xpc_type_dictionary;
#define XPC_TYPE_CONNECTION ((xpc_type_t)&_xpc_type_connection)
#define XPC_TYPE_DICTIONARY ((xpc_type_t)&_xpc_type_dictionary)
#define XPC_CONNECTION_MACH_SERVICE_LISTENER 1
xpc_type_t xpc_get_type(xpc_object_t o);
xpc_object_t xpc_retain(xpc_object_t o);
void xpc_release(xpc_object_t o);
xpc_connection_t xpc_connection_create_mach_service(const char *name, dispatch_queue_t q, uint64_t flags);
void xpc_connection_set_event_handler(xpc_connection_t c, void (^handler)(xpc_object_t));
void xpc_connection_activate(xpc_connection_t c);
void xpc_connection_send_message(xpc_connection_t c, xpc_object_t msg);
uid_t xpc_connection_get_euid(xpc_connection_t c);
xpc_object_t xpc_dictionary_create_reply(xpc_object_t msg);
uint64_t xpc_dictionary_get_uint64(xpc_object_t d, const char *key);
void xpc_dictionary_set_uint64(xpc_object_t d, const char *key, uint64_t v);
void xpc_dictionary_set_fd(xpc_object_t d, const char *key, int fd);
void xpc_dictionary_set_int64(xpc_object_t d, const char *key, int64_t v);
int xpc_dictionary_dup_fd(xpc_object_t d, const char *key);
