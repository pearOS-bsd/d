/* SPDX-License-Identifier: BSD-2-Clause */
/* the calls of libxpc (the Mac's public API) this daemon uses: the header tree of the open sources has no <xpc/xpc.h> */
#ifndef PEAR_XPC_DECL_H
#define PEAR_XPC_DECL_H
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <dispatch/dispatch.h>
typedef void *xpc_object_t;
typedef struct _xpc_connection_s *xpc_connection_t;
typedef const struct _xpc_type_s *xpc_type_t;
extern const struct _xpc_type_s _xpc_type_dictionary, _xpc_type_connection;
#define XPC_TYPE_DICTIONARY (&_xpc_type_dictionary)
#define XPC_TYPE_CONNECTION (&_xpc_type_connection)
#define XPC_CONNECTION_MACH_SERVICE_LISTENER 1
#define XPC_ARRAY_APPEND ((size_t)-1)
xpc_type_t xpc_get_type(xpc_object_t);
xpc_object_t xpc_retain(xpc_object_t);
void xpc_release(xpc_object_t);
xpc_connection_t xpc_connection_create_mach_service(const char *, dispatch_queue_t, uint64_t);
void xpc_connection_set_event_handler(xpc_connection_t, void (^)(xpc_object_t));
void xpc_connection_set_target_queue(xpc_connection_t, dispatch_queue_t);
void xpc_connection_resume(xpc_connection_t);
void xpc_connection_send_message(xpc_connection_t, xpc_object_t);
pid_t xpc_connection_get_pid(xpc_connection_t);
uid_t xpc_connection_get_euid(xpc_connection_t);
xpc_object_t xpc_dictionary_create(const char *const *, const xpc_object_t *, size_t);
xpc_object_t xpc_dictionary_create_reply(xpc_object_t);
xpc_object_t xpc_dictionary_get_value(xpc_object_t, const char *);
const char *xpc_dictionary_get_string(xpc_object_t, const char *);
uint64_t xpc_dictionary_get_uint64(xpc_object_t, const char *);
void xpc_dictionary_set_value(xpc_object_t, const char *, xpc_object_t);
void xpc_dictionary_set_string(xpc_object_t, const char *, const char *);
void xpc_dictionary_set_int64(xpc_object_t, const char *, int64_t);
void xpc_dictionary_set_uint64(xpc_object_t, const char *, uint64_t);
void xpc_dictionary_set_data(xpc_object_t, const char *, const void *, size_t);
xpc_object_t xpc_array_create(const xpc_object_t *, size_t);
void xpc_array_append_value(xpc_object_t, xpc_object_t);
size_t xpc_array_get_count(xpc_object_t);
const char *xpc_array_get_string(xpc_object_t, size_t);
void xpc_array_set_string(xpc_object_t, size_t, const char *);
#endif
