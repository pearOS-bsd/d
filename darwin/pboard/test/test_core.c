/* SPDX-License-Identifier: BSD-2-Clause
 * Host test of pbcore.c: two clients copy and paste through the protocol as CoreFoundation's CFPasteboard speaks it (message order of
 * CFPasteboardCreate / BeginGeneration / SetData + flush / refresh / request-data).  The messages follow the decompiled client; the test proves our
 * server logic, not Apple's behaviour: the live comparison against Apple's pboard is docs/development/DESKTOP-SERVICES.md "Pasteboard", step 3. */
#include <stdio.h>
#include <string.h>
#include "mock_xpc.h"
#include "../pbcore.h"

static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; printf("FAIL: %s (line %d)\n", m, __LINE__); } } while (0)
#define P "com.apple.pboard."
#define NAME "Apple CFPasteboard general"

/* the reply is the first message without a "message" key (invalidations to the same peer may be queued before it) */
static xpc_object_t call(xpc_object_t conn, xpc_object_t m)
{
	xpc_object_t r;
	pb_client_message(conn, m); xpc_release(m);
	while ((r = mx_take(conn)) && xpc_dictionary_get_string(r, "com.apple.pboard.message")) xpc_release(r);
	return r;
}
static xpc_object_t entry(long id, const char *flavor, const char *data, int promise)
{
	xpc_object_t d = xpc_dictionary_create(0, 0, 0);
	xpc_dictionary_set_string(d, "flavorName", flavor); xpc_dictionary_set_int64(d, "identifier", id);
	xpc_dictionary_set_uint64(d, "dataflags", 0); xpc_dictionary_set_bool(d, "hidden", 0); xpc_dictionary_set_bool(d, "promise", promise);
	if (data) { xpc_object_t x = xpc_data_create(data, strlen(data)); xpc_dictionary_set_value(d, "data", x); xpc_release(x); }
	return d;
}

int main(void)
{
	xpc_object_t A = mx_conn(100), B = mx_conn(200), m, r, arr, e;
	unsigned long gen0, chg;

	pb_client_new(A); pb_client_new(B);
	r = call(A, mx_msg(A, P "create", NAME));
	CHECK(r && xpc_dictionary_get_uint64(r, P "generation") == 0, "a fresh store is at generation 0 (measured on Apple's)");
	gen0 = xpc_dictionary_get_uint64(r, P "generation");
	CHECK(xpc_dictionary_get_bool(r, P "isOwner"), "the first client of a fresh store is the owner (measured)");
	CHECK(xpc_dictionary_get_uint64(r, P "change") != 0, "random change count");
	xpc_release(r);
	r = call(B, mx_msg(B, P "create", NAME)); xpc_release(r);

	/* A copies: begin-generation, then register-entries (CFPasteboardSetData + flush) */
	r = call(A, mx_msg(A, P "begin-generation", NAME));
	CHECK(xpc_dictionary_get_uint64(r, P "generation") == gen0 + 1, "begin-generation advances the generation");
	chg = xpc_dictionary_get_uint64(r, P "change"); xpc_release(r);
	CHECK(mx_take(B) != 0, "B is told to invalidate its cache");
	m = mx_msg(A, P "register-entries", NAME);
	xpc_dictionary_set_uint64(m, P "generation", gen0 + 1); xpc_dictionary_set_uint64(m, P "change", chg);
	arr = xpc_array_create(0, 0);
	e = entry(1, "public.utf8-plain-text", "hello", 0); xpc_array_append_value(arr, e); xpc_release(e);
	e = entry(1, "NSStringPboardType", "hello", 0); xpc_array_append_value(arr, e); xpc_release(e);
	xpc_dictionary_set_value(m, P "entry-array", arr); xpc_release(arr);
	r = call(A, m);
	CHECK(r && !xpc_dictionary_get_value(r, P "change") && !xpc_dictionary_get_value(r, P "error"), "register-entries answers with an empty reply (measured)");
	xpc_release(r);
	CHECK(pb_debug_entries(NAME) == 2, "two entries stored");

	/* B pastes: get-counts, refresh-cache, request-data */
	r = call(B, mx_msg(B, P "get-counts", NAME));
	CHECK(xpc_dictionary_get_uint64(r, P "generation") == gen0 + 1, "get-counts shows the new generation"); xpc_release(r);
	m = mx_msg(B, P "refresh-cache", NAME); xpc_dictionary_set_uint64(m, P "change", 0); xpc_dictionary_set_bool(m, P "includeAvailableData", 0);
	r = call(B, m);
	arr = xpc_dictionary_get_array(r, P "entry-array");
	CHECK(arr && xpc_array_get_count(arr) == 2, "refresh-cache lists both flavors");
	CHECK(arr && !xpc_dictionary_get_value(xpc_array_get_value(arr, 0), "data"), "metadata only without includeAvailableData");
	CHECK(arr && !strcmp(xpc_dictionary_get_string(xpc_array_get_value(arr, 0), "flavorName"), "public.utf8-plain-text"), "flavor order kept");
	xpc_release(r);
	m = mx_msg(B, P "request-data", NAME); xpc_dictionary_set_uint64(m, P "generation", gen0 + 1);
	e = entry(1, "public.utf8-plain-text", 0, 0); xpc_dictionary_set_value(m, P "entry", e); xpc_release(e);
	r = call(B, m);
	CHECK(!xpc_dictionary_get_value(r, P "error"), "request-data succeeds with no error key (measured)");
	e = xpc_dictionary_get_dictionary(r, P "entry");
	CHECK(e && xpc_data_get_length(xpc_dictionary_get_value(e, "data")) == 5 && !memcmp(xpc_data_get_bytes_ptr(xpc_dictionary_get_value(e, "data")), "hello", 5), "the data comes back");
	xpc_release(r);

	/* a lazy owner: has-entries first.  Measured on Apple's: B is told invalidate-entries, B's refresh does NOT wait (empty answer), register-entries tells B again */
	r = call(A, mx_msg(A, P "begin-generation", NAME)); xpc_release(r);
	while ((r = mx_take(B))) xpc_release(r);
	while ((r = mx_take(A))) xpc_release(r);
	m = mx_msg(A, P "has-entries", NAME); xpc_dictionary_set_uint64(m, P "generation", gen0 + 2); pb_client_message(A, m); xpc_release(m);
	r = mx_take(B);
	CHECK(r && !strcmp(xpc_dictionary_get_string(r, P "message"), P "invalidate-entries") && !xpc_dictionary_get_value(r, P "pboardName"), "has-entries: B hears invalidate-entries (no pboardName)");
	if (r) xpc_release(r);
	CHECK(mx_take(A) == 0, "the owner gets nothing back");
	m = mx_msg(B, P "refresh-cache", NAME); pb_client_message(B, m); xpc_release(m);
	r = mx_take(A); CHECK(r && !strcmp(xpc_dictionary_get_string(r, P "message"), P "flush-entries"), "refresh-cache of announced entries: the owner is asked to flush");
	if (r) xpc_release(r);
	CHECK(mx_take(B) == 0, "the reader waits");
	mx_answer();	/* an owner that drops the message: the reader gets what there is */
	r = mx_take(B); CHECK(r && xpc_array_get_count(xpc_dictionary_get_array(r, P "entry-array")) == 0, "then the refresh is answered");
	xpc_release(r);
	m = mx_msg(A, P "register-entries", NAME); xpc_dictionary_set_uint64(m, P "generation", gen0 + 2);
	arr = xpc_array_create(0, 0); e = entry(1, "public.url", "file:///x", 0); xpc_array_append_value(arr, e); xpc_release(e);
	e = entry(2, "x.promised", 0, 1); xpc_array_append_value(arr, e); xpc_release(e);
	xpc_dictionary_set_value(m, P "entry-array", arr); xpc_release(arr);
	r = call(A, m); xpc_release(r);
	r = mx_take(B); CHECK(r && !strcmp(xpc_dictionary_get_string(r, P "message"), P "invalidate-entries"), "register-entries: B hears invalidate-entries again"); if (r) xpc_release(r);
	r = call(B, ({ xpc_object_t q = mx_msg(B, P "refresh-cache", NAME); xpc_dictionary_set_uint64(q, P "change", 0); q; }));
	CHECK(r && xpc_array_get_count(xpc_dictionary_get_array(r, P "entry-array")) == 2, "after the register the refresh lists both entries");
	xpc_release(r);

	/* a promise: request-data waits, the owner is asked to flush; the owner's death ends the wait */
	m = mx_msg(B, P "request-data", NAME); xpc_dictionary_set_uint64(m, P "generation", gen0 + 2);
	e = entry(2, "x.promised", 0, 0); xpc_dictionary_set_value(m, P "entry", e); xpc_release(e);
	pb_client_message(B, m); xpc_release(m);
	r = mx_take(A);
	CHECK(r && !strcmp(xpc_dictionary_get_string(r, P "message"), P "flush-entries"), "request-data of a promise: the owner is asked to flush");
	if (r) xpc_release(r);
	CHECK(mx_take(B) == 0, "B waits");
	pb_client_gone(A);
	r = mx_take(B); CHECK(r && xpc_dictionary_get_value(r, P "error"), "a request does not hang when the owner dies"); if (r) xpc_release(r);

	/* a promise with a uuid: the owner gets fulfill-promise, registers the data, replies, and only then the reader is answered */
	{ static const unsigned char u[16] = { 1, 2, 3 };
	  xpc_object_t C = mx_conn(300);
	  unsigned long g;
	  pb_client_new(C);
	  r = call(C, mx_msg(C, P "begin-generation", NAME)); g = xpc_dictionary_get_uint64(r, P "generation"); xpc_release(r);
	  m = mx_msg(C, P "register-entries", NAME); xpc_dictionary_set_uint64(m, P "generation", g);
	  arr = xpc_array_create(0, 0); e = entry(1, "x.lazy", 0, 1); xpc_dictionary_set_uuid(e, "uuid", u); xpc_array_append_value(arr, e); xpc_release(e);
	  xpc_dictionary_set_value(m, P "entry-array", arr); xpc_release(arr);
	  r = call(C, m); xpc_release(r);
	  while ((r = mx_take(B))) xpc_release(r);
	  m = mx_msg(B, P "request-data", NAME); xpc_dictionary_set_uint64(m, P "generation", g);
	  e = entry(1, "x.lazy", 0, 0); xpc_dictionary_set_value(m, P "entry", e); xpc_release(e);
	  pb_client_message(B, m); xpc_release(m);
	  r = mx_take(C); CHECK(r && !strcmp(xpc_dictionary_get_string(r, P "message"), P "fulfill-promise"), "a promise: the owner is asked to fulfill it"); if (r) xpc_release(r);
	  CHECK(mx_take(B) == 0, "the reader waits for the owner's reply");
	  m = mx_msg(C, P "register-entries", NAME); xpc_dictionary_set_uint64(m, P "generation", g);
	  arr = xpc_array_create(0, 0); e = entry(1, "x.lazy", "late", 1); xpc_dictionary_set_uuid(e, "uuid", u); xpc_array_append_value(arr, e); xpc_release(e);
	  xpc_dictionary_set_value(m, P "entry-array", arr); xpc_release(arr);
	  r = call(C, m); xpc_release(r);
	  mx_answer();
	  r = mx_take(B); CHECK(r && xpc_dictionary_get_value(r, P "entry") && !xpc_dictionary_get_value(r, P "error"), "the reader gets the data"); if (r) xpc_release(r);
	}

	/* a stale register (an old generation) changes nothing */
	{ int n0 = pb_debug_entries(NAME);
	  m = mx_msg(B, P "register-entries", NAME); xpc_dictionary_set_uint64(m, P "generation", gen0);
	  arr = xpc_array_create(0, 0); e = entry(7, "x", "y", 0); xpc_array_append_value(arr, e); xpc_release(e);
	  xpc_dictionary_set_value(m, P "entry-array", arr); xpc_release(arr);
	  r = call(B, m); xpc_release(r);
	  CHECK(pb_debug_entries(NAME) == n0, "a stale generation is ignored"); }

	{ extern int mx_cancelled; int before = mx_cancelled;
	  r = call(B, mx_msg(B, P "get-paste-source", NAME)); CHECK(r && xpc_dictionary_get_int64(r, P "error") == -6, "bare get-paste-source: error -6 as Apple's"); xpc_release(r);
	  pb_client_message(B, mx_msg(B, P "make-generation-local", NAME)); CHECK(mx_cancelled == before + 1, "bare make-generation-local drops the connection as Apple's"); }
	printf("%d checks, %d failures\n", checks, fails);
	return fails != 0;
}
