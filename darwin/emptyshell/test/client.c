/* SPDX-License-Identifier: BSD-2-Clause */
/* test client of emptyshelld: client NAME... : for each NAME one xpc_connection_create_mach_service(NAME, 0, 0), one message {"ping": 1} with a reply handler; prints "NAME: reply <description>"
 * or "NAME: event <description>" for errors; waits 3 seconds for answers and prints "NAME: no answer" for services that stayed silent.  Built like the probes of tests/webkit (no SDK). */
extern int printf(const char *, ...); extern int fflush(void *); extern void *__stdoutp;
extern void *dlsym(void *, const char *); extern unsigned sleep(unsigned);
#define ANY ((void *)-2)
#define P(...) (printf(__VA_ARGS__), fflush(__stdoutp))
struct blk { void *isa; int flags, reserved; void (*invoke)(void *, void *); void *desc; int idx; };
static struct { unsigned long reserved, size; } desc = { 0, sizeof(struct blk) };
static char *(*descr)(void *);
static const char *names[64]; static int got[64];
static void on_reply(void *b, void *obj) { int i = ((struct blk *)b)->idx; got[i] = 1; P("%s: reply %s\n", names[i], descr(obj)); }
static void on_event(void *b, void *obj) { (void)b; (void)obj; }
int main(int argc, char **argv)
{
	void *(*create)(const char *, void *, unsigned long) = dlsym(ANY, "xpc_connection_create_mach_service");
	void (*seth)(void *, void *) = dlsym(ANY, "xpc_connection_set_event_handler");
	void (*resume)(void *) = dlsym(ANY, "xpc_connection_resume");
	void (*sendr)(void *, void *, void *, void *) = dlsym(ANY, "xpc_connection_send_message_with_reply");
	void *(*dict)(void *, void *, unsigned long) = dlsym(ANY, "xpc_dictionary_create");
	void (*seti)(void *, const char *, long long) = dlsym(ANY, "xpc_dictionary_set_int64");
	void *isa = dlsym(ANY, "_NSConcreteGlobalBlock");
	static struct blk rb[64], eb; int i;
	descr = dlsym(ANY, "xpc_copy_description");
	if (!create || !seth || !resume || !sendr || !dict || !seti || !isa || !descr) { P("missing libxpc symbols\n"); return 99; }
	eb.isa = isa; eb.flags = 1 << 28; eb.invoke = on_event; eb.desc = &desc;
	for (i = 1; i < argc && i < 64; i++) {
		void *c = create(argv[i], 0, 0), *m = dict(0, 0, 0);
		names[i] = argv[i]; rb[i].isa = isa; rb[i].flags = 1 << 28; rb[i].invoke = on_reply; rb[i].desc = &desc; rb[i].idx = i;
		seth(c, &eb); resume(c); seti(m, "ping", 1); sendr(c, m, 0, &rb[i]);
	}
	sleep(3);
	for (i = 1; i < argc && i < 64; i++) if (!got[i]) P("%s: no answer\n", argv[i]);
	return 0;
}
