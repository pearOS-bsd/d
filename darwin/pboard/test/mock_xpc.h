#ifndef MOCK_XPC_H
#define MOCK_XPC_H
#include <stddef.h>
typedef void *xpc_object_t;
enum { MX_DICT = 1, MX_ARR, MX_STR, MX_INT, MX_UINT, MX_BOOL, MX_UUID, MX_DATA, MX_CONN };
typedef struct mx { int t, rc, n, nout, pid; long i; char *s; size_t len; unsigned char u[16]; char *k[64]; struct mx *v[64]; struct mx *conn; struct mx *out[64]; } mx;
xpc_object_t mx_conn(int pid);
xpc_object_t mx_msg(xpc_object_t conn, const char *cmd, const char *name);
xpc_object_t mx_take(xpc_object_t conn);
void mx_answer(void);
xpc_object_t xpc_retain(xpc_object_t o);
void xpc_release(xpc_object_t o);
void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *s);
void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long i);
void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long i);
void xpc_dictionary_set_bool(xpc_object_t d, const char *k, _Bool b);
void xpc_dictionary_set_value(xpc_object_t d, const char *k, xpc_object_t v);
void xpc_dictionary_set_uuid(xpc_object_t d, const char *k, const unsigned char *u);
xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n);
xpc_object_t xpc_array_create(const xpc_object_t *o, size_t n);
void xpc_array_append_value(xpc_object_t a, xpc_object_t v);
size_t xpc_array_get_count(xpc_object_t a);
xpc_object_t xpc_array_get_value(xpc_object_t a, size_t i);
xpc_object_t xpc_data_create(const void *b, size_t n);
size_t xpc_data_get_length(xpc_object_t d);
const void *xpc_data_get_bytes_ptr(xpc_object_t d);
const char *xpc_dictionary_get_string(xpc_object_t d, const char *k);
long xpc_dictionary_get_int64(xpc_object_t d, const char *k);
unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
_Bool xpc_dictionary_get_bool(xpc_object_t d, const char *k);
xpc_object_t xpc_dictionary_get_value(xpc_object_t d, const char *k);
xpc_object_t xpc_dictionary_get_array(xpc_object_t d, const char *k);
xpc_object_t xpc_dictionary_get_dictionary(xpc_object_t d, const char *k);
#endif
