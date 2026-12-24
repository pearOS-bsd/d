/* SPDX-License-Identifier: BSD-2-Clause
 * A tiny in-memory XPC for testing pbcore.c on any host (the real daemon links libxpc).  Dictionaries, arrays, strings, ints, bools, uuids, data;
 * a "connection" records the messages sent to it. */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "mock_xpc.h"

static mx *mk(int t) { mx *o = calloc(1, sizeof *o); o->t = t; o->rc = 1; return o; }
xpc_object_t xpc_retain(xpc_object_t o) { ((mx *)o)->rc++; return o; }
void xpc_release(xpc_object_t o) { mx *x = o; if (--x->rc > 0) return; if (x->t == MX_DICT || x->t == MX_ARR) { int i; for (i = 0; i < x->n; i++) { free(x->k[i]); xpc_release(x->v[i]); } } free(x); }
xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n) { (void)k; (void)v; (void)n; return mk(MX_DICT); }
static mx *find(mx *d, const char *k) { int i; if (!d || d->t != MX_DICT) return 0; for (i = 0; i < d->n; i++) if (!strcmp(d->k[i], k)) return d->v[i]; return 0; }
void xpc_dictionary_set_value(xpc_object_t d, const char *k, xpc_object_t v) { mx *x = d; int i; for (i = 0; i < x->n; i++) if (!strcmp(x->k[i], k)) { xpc_release(x->v[i]); x->v[i] = xpc_retain(v); return; } x->k[x->n] = strdup(k); x->v[x->n++] = xpc_retain(v); }
static void setnew(xpc_object_t d, const char *k, mx *v) { xpc_dictionary_set_value(d, k, v); xpc_release(v); }
void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *s) { mx *v = mk(MX_STR); v->s = strdup(s); setnew(d, k, v); }
void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long i) { mx *v = mk(MX_INT); v->i = i; setnew(d, k, v); }
void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long i) { mx *v = mk(MX_UINT); v->i = (long)i; setnew(d, k, v); }
void xpc_dictionary_set_bool(xpc_object_t d, const char *k, _Bool b) { mx *v = mk(MX_BOOL); v->i = b; setnew(d, k, v); }
void xpc_dictionary_set_uuid(xpc_object_t d, const char *k, const unsigned char *u) { mx *v = mk(MX_UUID); memcpy(v->u, u, 16); setnew(d, k, v); }
xpc_object_t xpc_data_create(const void *b, size_t n) { mx *v = mk(MX_DATA); v->s = malloc(n + 1); memcpy(v->s, b, n); v->len = n; return v; }
size_t xpc_data_get_length(xpc_object_t d) { return ((mx *)d)->len; }
const void *xpc_data_get_bytes_ptr(xpc_object_t d) { return ((mx *)d)->s; }
const char *xpc_dictionary_get_string(xpc_object_t d, const char *k) { mx *v = find(d, k); return v && v->t == MX_STR ? v->s : 0; }
long xpc_dictionary_get_int64(xpc_object_t d, const char *k) { mx *v = find(d, k); return v ? v->i : 0; }
unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k) { mx *v = find(d, k); return v ? (unsigned long)v->i : 0; }
_Bool xpc_dictionary_get_bool(xpc_object_t d, const char *k) { mx *v = find(d, k); return v ? v->i != 0 : 0; }
xpc_object_t xpc_dictionary_get_value(xpc_object_t d, const char *k) { return find(d, k); }
xpc_object_t xpc_dictionary_get_array(xpc_object_t d, const char *k) { mx *v = find(d, k); return v && v->t == MX_ARR ? v : 0; }
xpc_object_t xpc_dictionary_get_dictionary(xpc_object_t d, const char *k) { mx *v = find(d, k); return v && v->t == MX_DICT ? v : 0; }
const unsigned char *xpc_dictionary_get_uuid(xpc_object_t d, const char *k) { mx *v = find(d, k); return v && v->t == MX_UUID ? v->u : 0; }
xpc_object_t xpc_array_create(const xpc_object_t *o, size_t n) { (void)o; (void)n; return mk(MX_ARR); }
void xpc_array_append_value(xpc_object_t a, xpc_object_t v) { mx *x = a; x->k[x->n] = 0; x->v[x->n++] = xpc_retain(v); }
size_t xpc_array_get_count(xpc_object_t a) { return ((mx *)a)->n; }
xpc_object_t xpc_array_get_value(xpc_object_t a, size_t i) { return ((mx *)a)->v[i]; }
/* a reply remembers the connection of the request (remote) */
xpc_object_t xpc_dictionary_create_reply(xpc_object_t m) { mx *r = mk(MX_DICT); r->conn = ((mx *)m)->conn; return r; }
xpc_object_t xpc_dictionary_get_remote_connection(xpc_object_t m) { return ((mx *)m)->conn; }
void xpc_connection_send_message(xpc_object_t c, xpc_object_t m) { mx *x = c; x->out[x->nout++] = xpc_retain(m); }
int xpc_connection_get_pid(xpc_object_t c) { return ((mx *)c)->pid; }
xpc_object_t mx_conn(int pid) { mx *c = mk(MX_CONN); c->pid = pid; return c; }
xpc_object_t mx_msg(xpc_object_t conn, const char *cmd, const char *name) { mx *m = mk(MX_DICT); m->conn = conn; xpc_dictionary_set_string(m, "com.apple.pboard.message", cmd); xpc_dictionary_set_string(m, "com.apple.pboard.pboardName", name); return m; }
xpc_object_t mx_take(xpc_object_t conn) { mx *c = conn; if (!c->nout) return 0; xpc_object_t m = c->out[0]; memmove(c->out, c->out + 1, --c->nout * sizeof *c->out); return m; }
int mx_cancelled; void xpc_connection_cancel(xpc_object_t c) { (void)c; mx_cancelled++; }
/* a message that wants a reply: recorded like any other; the test answers it with mx_answer() */
static void (*ask_done)(void *, xpc_object_t); static void *ask_ctx;
void pb_ask_peer(xpc_object_t c, xpc_object_t m, void (*done)(void *, xpc_object_t), void *ctx) { xpc_connection_send_message(c, m); ask_done = done; ask_ctx = ctx; }
void mx_answer(void) { if (ask_done) ask_done(ask_ctx, 0); ask_done = 0; }
