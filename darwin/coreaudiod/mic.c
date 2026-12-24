/* The microphone permission of the programs that record.  BSD-2-Clause.
 * As on a Mac, coreaudiod asks TCC about the client that starts an input device, and the client gets silence until the answer is "allowed".  The question is libTCC's
 * wire ("TCCAccessRequest" with the client's audit token as target_token, research/docs/TCC-WIRE.md) to com.apple.tccd, the instance of the user; coreaudiod has the
 * entitlement com.apple.private.tcc.manager.check-by-audit-token for kTCCServiceMicrophone.  tccd shows the consent alert when the user was not asked yet. */
#include "mic.h"

typedef void *xpc_object_t;
typedef unsigned long size_t;
extern xpc_object_t xpc_connection_create_mach_service(const char *name, void *q, unsigned long long flags);
extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern void xpc_connection_resume(xpc_object_t c);
extern xpc_object_t xpc_connection_send_message_with_reply_sync(xpc_object_t c, xpc_object_t m);
extern xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n);
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_dictionary_set_bool(xpc_object_t d, const char *k, int v);
extern void xpc_dictionary_set_data(xpc_object_t d, const char *k, const void *p, size_t n);
extern int xpc_dictionary_get_bool(xpc_object_t d, const char *k);
extern void *xpc_get_type(xpc_object_t o);
extern void xpc_release(xpc_object_t o);
extern const struct _xpc_type_s _xpc_type_dictionary;
extern void *malloc(size_t n);
extern void free(void *p);

struct question { unsigned int token[8]; int *allowed; int generation, *current; };

static void *
ask(void *arg)
{
	struct question *q = arg;
	xpc_object_t c = xpc_connection_create_mach_service("com.apple.tccd", 0, 0), m, r;

	if (c) {
		xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
		xpc_connection_resume(c);
		m = xpc_dictionary_create(0, 0, 0);
		xpc_dictionary_set_string(m, "function", "TCCAccessRequest");
		xpc_dictionary_set_string(m, "service", "kTCCServiceMicrophone");
		xpc_dictionary_set_bool(m, "preflight", 0);
		xpc_dictionary_set_data(m, "target_token", q->token, sizeof(q->token));
		xpc_dictionary_set_string(m, "TCCD_MSG_ID", "coreaudiod");
		r = xpc_connection_send_message_with_reply_sync(c, m);		/* waits for the user's answer */
		if (xpc_get_type(r) == (void *)&_xpc_type_dictionary && xpc_dictionary_get_bool(r, "result") && *q->current == q->generation)
			__atomic_store_n(q->allowed, 1, __ATOMIC_RELEASE);
		xpc_release(r);
		xpc_release(m);
		xpc_release(c);
	}
	free(q);
	return (0);
}

/* *allowed is set to 1 when TCC allows the process of the token; *generation says whether the question is still the one of this run */
void
mic_ask(const unsigned int token[8], int *allowed, int *generation)
{
	struct question *q = malloc(sizeof(*q));
	pthread_t t;
	int i;

	__atomic_store_n(allowed, 0, __ATOMIC_RELEASE);
	++*generation;
	if (!q)
		return;
	for (i = 0; i < 8; i++)
		q->token[i] = token[i];
	q->allowed = allowed; q->current = generation; q->generation = *generation;
	if (pthread_create(&t, 0, ask, q))
		free(q);
	else
		pthread_detach(t);
}
