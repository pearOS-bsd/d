/* demand: what launchd does with a job's Mach service port when the job is killed.  The Mac's launchd keeps the port: a client's send right stays good and the next message
 * starts the job again (launchd.plist(5), MachServices: "clients ... remain oblivious to the demand nature of the job").  The same source runs on a Mac and on pearOS
 * (no header: libSystem.tbd).  test/demand.sh runs it.  BSD-2-Clause, pearOS.
 *   demand server NAME [exit]   the job: checks NAME in and answers every request with its pid (exit: ends after one answer)
 *   demand client NAME          looks NAME up once, asks, kills the server, asks again on the SAME send right
 *   demand queued NAME          as client, but looks at the port type only after the answer (the request is sent right after the kill)
 *   demand poke NAME PID        any job of the system: takes NAME's port, kills PID, sends an empty message on the SAME send right (that must start the job again) */
typedef unsigned int u32;
struct msg { u32 bits, size, remote, local, voucher; int id; int pid; char trailer[80]; };
extern u32 mach_task_self_, bootstrap_port;
extern int bootstrap_check_in(u32 bp, const char *name, u32 *port);
extern int bootstrap_look_up(u32 bp, const char *name, u32 *port);
extern int mach_msg(struct msg *m, int option, u32 ssize, u32 rsize, u32 rname, u32 timeout, u32 notify);
extern int mach_port_allocate(u32 task, u32 right, u32 *name);
extern int mach_port_type(u32 task, u32 name, u32 *type);
extern int printf(const char *f, ...);
extern int kill(int pid, int sig);
extern int getpid(void);
extern unsigned int sleep(unsigned int s);

static int
ask(u32 svc, const char *tag)
{
	struct msg m = { 0 };
	u32 rp = 0;
	int kr;

	mach_port_allocate(mach_task_self_, 1, &rp);
	m.bits = 19 | (21 << 8);		/* COPY_SEND, MAKE_SEND_ONCE */
	m.size = 28; m.remote = svc; m.local = rp; m.id = 4242;
	kr = mach_msg(&m, 1 | 0x10, 28, 0, 0, 3000, 0);
	if (kr != 0) { printf("%s send 0x%x\n", tag, kr); return (-1); }
	kr = mach_msg(&m, 2 | 0x100, 0, sizeof(m), rp, 30000, 0);
	printf("%s receive 0x%x id %d\n", tag, kr, kr ? 0 : m.id);
	return (kr == 0 && m.id == 4343 ? m.pid : -1);
}

static int
same(const char *a, const char *b)
{
	while (*a && *a == *b) { a++; b++; }
	return (*a == *b);
}

int
main(int argc, char **argv)
{
	u32 svc = 0, again = 0, ty = 0;
	int pid, pid2, kr;

	if (argc < 3) return (2);
	if (same(argv[1], "server")) {
		struct msg m;

		kr = bootstrap_check_in(bootstrap_port, argv[2], &svc);
		printf("server check-in 0x%x\n", kr);
		if (kr) return (1);
		for (;;) {
			if (mach_msg(&m, 2, 0, sizeof(m), svc, 0, 0) != 0 || m.id != 4242) continue;
			m.bits &= 0x1f;			/* the reply right came as the remote port */
			m.size = 28; m.local = 0; m.id = 4343; m.pid = getpid();
			mach_msg(&m, 1, 28, 0, 0, 0, 0);
			if (argc > 3) return (0);
		}
	}
	kr = bootstrap_look_up(bootstrap_port, argv[2], &svc);
	printf("look-up 0x%x\n", kr);
	if (kr) return (1);
	if (same(argv[1], "poke")) {
		struct msg m = { 0 };

		for (pid = 0; argc > 3 && *argv[3]; argv[3]++) pid = pid * 10 + *argv[3] - '0';
		if (pid > 1) kill(pid, 9);
		sleep(2);
		mach_port_type(mach_task_self_, svc, &ty);
		m.bits = 19; m.size = 24; m.remote = svc; m.id = 4242;
		kr = mach_msg(&m, 1 | 0x10, 24, 0, 0, 3000, 0);
		printf("after the kill: dead name %d, send 0x%x\n", (ty & 0x100000) != 0, kr);
		return ((ty & 0x100000) != 0 || kr != 0);
	}
	if ((pid = ask(svc, "first")) <= 0) return (1);
	kill(pid, 9);
	if (!same(argv[1], "queued")) {
		sleep(3);
		mach_port_type(mach_task_self_, svc, &ty);
		printf("after the kill: dead name %d, the old server runs %d\n", (ty & 0x100000) != 0, kill(pid, 0) == 0);
	}
	pid2 = ask(svc, "same right");
	printf("new instance %d\n", pid2 > 0 && pid2 != pid);
	kr = bootstrap_look_up(bootstrap_port, argv[2], &again);
	printf("look-up again 0x%x same port %d\n", kr, again == svc);
	if (pid2 > 0) kill(pid2, 9);
	return (pid2 > 0 && pid2 != pid && again == svc ? 0 : 1);
}
