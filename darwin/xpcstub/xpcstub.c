/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * xpcstub NAME: a Mach service that takes every XPC connection and answers every message that has a reply with an empty dictionary.  For helper services of the Mac that a
 * program only needs to find (the look-up must succeed) and that it never or rarely asks anything: a missing name makes the client's look-up fail at once and many clients
 * (Pafari's SafariPlatformSupport library: 106 485 look-ups of com.apple.SafariPlatformSupport.Helper in 15 minutes) retry in a tight loop.  -v prints every message.
 * No SDK: libSystem only, libxpc through dlsym and a hand-made block (as tests/webkit/xpcdump.c).
 */
extern long write(int, const void *, unsigned long);
extern void *dlsym(void *, const char *);
extern int strcmp(const char *, const char *);
extern unsigned sleep(unsigned);
#define ANY ((void *)-2)

struct blk { void *isa; int flags, reserved; void (*invoke)(void *, void *); void *desc; };
static struct { unsigned long reserved, size; } desc = { 0, sizeof(struct blk) };
static char *(*descr)(void *);
static void (*free_)(void *);
static void (*seth)(void *, void *), (*resume)(void *), (*sendm)(void *, void *);
static void *(*mkreply)(void *), *(*remote)(void *);
static struct blk peerblk, listblk;
static int verbose;

static void
on_peer(void *b, void *obj)
{
	void *r;

	(void)b;
	if (verbose && descr) {
		char *d = descr(obj);

		{ unsigned long n = 0; while (d[n]) n++; write(1, d, n); }
		write(1, "\n", 1);
		free_(d);
	}
	r = mkreply(obj);		/* NULL for a message that wants no reply, and for the error objects */
	if (r != 0)
		sendm(remote(obj), r);		/* to the connection the message came from (it was sent to the message object before: libxpc trapped on the first reply) */
}

static void
on_listener(void *b, void *conn)
{
	(void)b;
	seth(conn, &peerblk);
	resume(conn);
}

int
main(int argc, char **argv)
{
	void *(*create)(const char *, void *, unsigned long) = dlsym(ANY, "xpc_connection_create_mach_service");
	void *isa = dlsym(ANY, "_NSConcreteGlobalBlock");
	void *c;
	int i;

	descr = dlsym(ANY, "xpc_copy_description");
	free_ = dlsym(ANY, "free");
	seth = dlsym(ANY, "xpc_connection_set_event_handler");
	resume = dlsym(ANY, "xpc_connection_resume");
	mkreply = dlsym(ANY, "xpc_dictionary_create_reply");
	remote = dlsym(ANY, "xpc_dictionary_get_remote_connection");
	sendm = dlsym(ANY, "xpc_connection_send_message");
	if (argc < 2 || !create || !isa || !seth || !resume || !sendm || !mkreply || !remote) {
		write(2, "usage: xpcstub NAME [-v]\n", 25);
		return (99);
	}
	for (i = 2; i < argc; i++)
		if (strcmp(argv[i], "-v") == 0)
			verbose = 1;
	peerblk.isa = isa; peerblk.flags = 1 << 28; peerblk.invoke = on_peer; peerblk.desc = &desc;
	listblk.isa = isa; listblk.flags = 1 << 28; listblk.invoke = on_listener; listblk.desc = &desc;
	c = create(argv[1], 0, 1 /* XPC_CONNECTION_MACH_SERVICE_LISTENER */);
	seth(c, &listblk);
	resume(c);
	for (;;)
		sleep(1000);
}
