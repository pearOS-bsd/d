/* launched: the launcher's side of the open path, against our appleeventsd (macOS): command 700 (a process was launched: pid, asn, bundle id, supressOAPP) is answered,
 * a lookup (command 300) for that pid then waits until the process has checked in (command 100), the reply of the check-in says supressOAPP true, and the lookup is answered
 * with the process's entry (asn as announced).  Seen with Apple's AE.framework in `open` on pearOS; the check-in is made here by the process itself, as the announced pid.
 *   clang test/launched.c -o launched && __APPLEEVENTSSERVICENAME=com.pearos.t.aed ./launched      Our own code (BSD-2-Clause). */
#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fails;
#define CHECK(c, ...) do { if (c) { printf("ok: "); } else { printf("FAIL: "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)

static xpc_connection_t conn(const char *name)
{
	xpc_connection_t c = xpc_connection_create_mach_service(name, NULL, getenv("__APPLEEVENTSSERVICENAME") ? 0 : 2);	/* Apple's daemon is a system service (privileged flag) */
	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(c);
	return c;
}

int main(void)
{
	const char *name = getenv("__APPLEEVENTSSERVICENAME") ? getenv("__APPLEEVENTSSERVICENAME") : "com.apple.coreservices.appleevents";
	xpc_connection_t launcher = conn(name), lookup = conn(name), app = conn(name);
	int64_t me = getpid();
	xpc_object_t m, r;

	m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m, "command", 700); xpc_dictionary_set_int64(m, "pid", me); xpc_dictionary_set_uint64(m, "asn", 0x7007);
	xpc_dictionary_set_string(m, "bundleID", "test.launched"); xpc_dictionary_set_string(m, "appName", "Launched"); xpc_dictionary_set_int64(m, "signature", 0x6c6e6368);
	xpc_dictionary_set_bool(m, "noHintedPort", false); xpc_dictionary_set_bool(m, "supressOAPP", true);
	r = xpc_connection_send_message_with_reply_sync(launcher, m);
	if (getenv("LAUNCHED_VERBOSE")) { char *d = xpc_copy_description(r); printf("700 reply: %s\n", d); free(d); }
	CHECK(xpc_get_type(r) == XPC_TYPE_DICTIONARY && xpc_dictionary_get_bool(r, "success"), "700: success");

	__block xpc_object_t answer = NULL;
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m, "command", 300); xpc_dictionary_set_uint64(m, "asn", 0x7007);
	xpc_connection_send_message_with_reply(lookup, m, dispatch_get_global_queue(0, 0), ^(xpc_object_t reply) { answer = reply; xpc_retain(reply); dispatch_semaphore_signal(done); });
	CHECK(dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 1500 * NSEC_PER_MSEC)) != 0, "300 for the launched process waits (no answer in 1.5 s)");

	mach_port_t port;
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port);
	mach_port_insert_right(mach_task_self(), port, port, MACH_MSG_TYPE_MAKE_SEND);
	m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m, "command", 100); xpc_dictionary_set_string(m, "appName", "Launched"); xpc_dictionary_set_int64(m, "signature", 0x6c6e6368);
	xpc_dictionary_set_bool(m, "needsProcessAssertions", false); xpc_dictionary_set_mach_send(m, "port", port);
	r = xpc_connection_send_message_with_reply_sync(app, m);
	if (getenv("LAUNCHED_VERBOSE")) { char *d = xpc_copy_description(r); printf("100 reply: %s\n", d); free(d); }
	CHECK(xpc_get_type(r) == XPC_TYPE_DICTIONARY && xpc_dictionary_get_bool(r, "success") && xpc_dictionary_get_bool(r, "supressOAPP"), "100: check-in answers success and supressOAPP true (as announced)");

	CHECK(dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 5000 * NSEC_PER_MSEC)) == 0, "the waiting lookup is answered after the check-in");
	if (answer) {
		xpc_object_t res = xpc_dictionary_get_value(answer, "result");
		CHECK(res && xpc_get_type(res) == XPC_TYPE_ARRAY && xpc_array_get_count(res) == 1, "the answer has one entry");
		if (res && xpc_array_get_count(res) == 1) {
			xpc_object_t e = xpc_array_get_value(res, 0);
			CHECK(xpc_dictionary_get_uint64(e, "asn") == 0x7007 && xpc_dictionary_get_int64(e, "pid") == me, "the entry has the announced asn and the pid");
		}
	}
	printf("%d failures\n", fails);
	return fails;
}
