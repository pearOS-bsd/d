/* SPDX-License-Identifier: BSD-2-Clause */
/* test client of launchd's multiple instances: N xpc_connection_create() of the XPC service NAME (look-up type 5, 0x324), each with a first message.  Every connection must get a process
 * of its own when the service's XPCService dictionary says _MultipleInstances.  Built like the probes of tests/webkit (no SDK): ./xpcmulti NAME N [SECONDS] */
extern int printf(const char *, ...); extern int fflush(void *); extern void *__stdoutp;
extern void *dlsym(void *, const char *); extern unsigned sleep(unsigned); extern int atoi(const char *);
#define ANY ((void *)-2)
#define P(...) (printf(__VA_ARGS__), fflush(__stdoutp))
struct blk { void *isa; int flags, reserved; void (*invoke)(void *, void *); void *desc; };
static struct { unsigned long reserved, size; } desc = { 0, sizeof(struct blk) };
static void on_event(void *b, void *obj) { (void)b; (void)obj; }
int main(int argc, char **argv)
{
	void *(*create)(const char *, void *) = dlsym(ANY, "xpc_connection_create");
	void (*seth)(void *, void *) = dlsym(ANY, "xpc_connection_set_event_handler");
	void (*resume)(void *) = dlsym(ANY, "xpc_connection_resume");
	void (*send)(void *, void *) = dlsym(ANY, "xpc_connection_send_message");
	void *(*dict)(void *, void *, unsigned long) = dlsym(ANY, "xpc_dictionary_create");
	void (*sets)(void *, const char *, const char *) = dlsym(ANY, "xpc_dictionary_set_string");
	void *isa = dlsym(ANY, "_NSConcreteGlobalBlock");
	static struct blk b;
	int n = argc > 2 ? atoi(argv[2]) : 2, i;

	if (!create || !seth || !resume || !send || !dict || !sets || !isa) { P("missing libxpc symbols\n"); return 99; }
	b.isa = isa; b.flags = 1 << 28; b.invoke = on_event; b.desc = &desc;
	for (i = 0; i < n; i++) {
		void *c = create(argv[1], 0), *m;

		seth(c, &b);
		resume(c);
		m = dict(0, 0, 0); sets(m, "hello", "world");
		send(c, m);
		P("connection %d: %p\n", i, c);
	}
	sleep(argc > 3 ? (unsigned)atoi(argv[3]) : 3);
	return 0;
}
