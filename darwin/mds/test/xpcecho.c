/* xpcecho: the smallest XPC service (no mds code) and its client, to tell a flake of the lab's XPC / Mach emulation from a flake of mds.
 *   xpcecho serve NAME      listener, answers every dictionary with {ok: 1} and logs the peer connections to stderr
 *   xpcecho call NAME N [MESSAGE]   N rounds: connect, one message with a reply, 3 s timeout; prints how many were answered */
typedef void *xpc_object_t; typedef void (^xpc_handler_t)(xpc_object_t);
extern xpc_object_t xpc_connection_create_mach_service(const char *, void *, unsigned long); extern void xpc_connection_set_event_handler(xpc_object_t, xpc_handler_t); extern void xpc_connection_resume(xpc_object_t);
extern void *xpc_get_type(xpc_object_t); extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t); extern void xpc_connection_send_message(xpc_object_t, xpc_object_t); extern void xpc_release(xpc_object_t);
extern void xpc_dictionary_set_string(xpc_object_t, const char *, const char *);
extern xpc_object_t xpc_dictionary_create(const char *const *, const xpc_object_t *, unsigned long); extern void xpc_dictionary_set_int64(xpc_object_t, const char *, long);
extern void xpc_connection_send_message_with_reply(xpc_object_t, xpc_object_t, void *, xpc_handler_t); extern void xpc_connection_cancel(xpc_object_t);
extern char _xpc_type_connection; extern int strcmp(const char *, const char *); extern long atol(const char *); extern int usleep(unsigned); extern int dprintf(int, const char *, ...); extern void dispatch_main(void);
extern void *dispatch_semaphore_create(long); extern long dispatch_semaphore_wait(void *, unsigned long); extern long dispatch_semaphore_signal(void *); extern unsigned long dispatch_time(unsigned long, long); extern void *dispatch_get_global_queue(long, unsigned long); extern void *dispatch_queue_create(const char *, void *);
int main(int argc, char **argv) {
	if (argc < 3) return 2;
	if (!strcmp(argv[1], "serve")) {
		xpc_object_t l = xpc_connection_create_mach_service(argv[2], 0, 1);
		xpc_connection_set_event_handler(l, ^(xpc_object_t p) { if (xpc_get_type(p) == &_xpc_type_connection) { dprintf(2, "peer\n"); xpc_connection_set_event_handler(p, ^(xpc_object_t m) { if (xpc_get_type(m) == &_xpc_type_connection) return; xpc_object_t r = xpc_dictionary_create_reply(m); if (r) { xpc_dictionary_set_int64(r, "ok", 1); xpc_connection_send_message(p, r); xpc_release(r); } }); xpc_connection_resume(p); } });
		xpc_connection_resume(l); dispatch_main(); return 0;
	} else {
		long n = argc > 3 ? atol(argv[3]) : 1, i, ok = 0; void *q = dispatch_queue_create("c", 0);
		for (i = 0; i < n; i++) {
			xpc_object_t c = xpc_connection_create_mach_service(argv[2], q, 0); void *sem = dispatch_semaphore_create(0); __block int got = 0;
			xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; }); xpc_connection_resume(c);
			xpc_object_t m = xpc_dictionary_create(0, 0, 0); xpc_dictionary_set_int64(m, "x", i); if (argc > 4) xpc_dictionary_set_string(m, "message", argv[4]);
			xpc_connection_send_message_with_reply(c, m, q, ^(xpc_object_t r) { if (xpc_get_type(r) != &_xpc_type_connection) got = 1; dispatch_semaphore_signal(sem); });
			if (!dispatch_semaphore_wait(sem, dispatch_time(0, 3000000000L)) && got) ok++; else dprintf(1, "round %ld: no answer\n", i);
			xpc_connection_cancel(c);
		}
		dprintf(1, "rounds %ld answered %ld\n", n, ok);
	}
	return 0;
}
