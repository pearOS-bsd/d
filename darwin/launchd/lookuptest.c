/* test client: asks the bootstrap port for a service by name, as a Mac program does (bootstrap_look_up), and prints the result.  sh: ./lookuptest com.apple.bsd.dirhelper
 * Domains (test/domains.sh): -m prints the manager name, uid and pid (launchctl managername / manageruid / managerpid: vproc_swap), -u UID [NAME] is bootstrap_look_up_per_user (no NAME: the port
 * of the user's domain), -r NAME registers a port of its own under NAME in its pid domain (bootstrap_register2, flags 1) and looks it up, -i prints the pid and the uid. */
typedef unsigned int u32;
extern u32 bootstrap_port, mach_task_self_;
extern int bootstrap_look_up(u32 bp, const char *name, u32 *port);
extern int bootstrap_look_up_per_user(u32 bp, const char *name, unsigned uid, u32 *port);
extern int bootstrap_register2(u32 bp, const char *name, u32 port, unsigned long flags);
extern void *vproc_swap_string(void *v, int key, const char *in, char **out);
extern void *vproc_swap_integer(void *v, int key, const long long *in, long long *out);
extern int mach_port_allocate(u32 task, u32 right, u32 *name);
extern int mach_port_insert_right(u32 task, u32 name, u32 poly, u32 poly_poly);
extern int kill(int pid, int sig);
extern int getpid(void);
extern int getuid(void);
extern long write(int fd, const void *buf, unsigned long n);
static void out(const char *s) { unsigned long n = 0; while (s[n]) n++; write(1, s, n); }
static void outx(u32 v) { char b[9]; int i; for (i = 7; i >= 0; i--, v >>= 4) b[i] = "0123456789abcdef"[v & 15]; b[8] = 0; out(b); }
static void outd(long long v) { char b[24]; int n = 23; b[n] = 0; if (v == 0) b[--n] = '0'; for (; v > 0; v /= 10) b[--n] = (char)('0' + v % 10); out(b + n); }
int
main(int argc, char **argv)
{
	u32 port = 0;
	int kr;

	if (argc > 1 && argv[1][0] == '-' && argv[1][1]) {
		switch (argv[1][1]) {
		case 'm': {
			char *name = 0; long long uid = -1, pid = -1;

			kr = vproc_swap_string(0, 6, 0, &name) == 0;
			vproc_swap_integer(0, 3, 0, &uid);
			vproc_swap_integer(0, 4, 0, &pid);
			out("manager: name "); out(kr && name ? name : "(none)"); out(" uid "); outd(uid); out(" pid "); outd(pid); out("\n");
			return (0);
		}
		case 'i':
			out("pid "); outd(getpid()); out(" uid "); outd(getuid()); out("\n");
			return (0);
		case 'u': {
			unsigned uid = 0; const char *a = argc > 2 ? argv[2] : "0"; int k;

			for (k = 0; a[k] >= '0' && a[k] <= '9'; k++) uid = uid * 10 + (unsigned)(a[k] - '0');
			kr = bootstrap_look_up_per_user(bootstrap_port, argc > 3 ? argv[3] : 0, uid, &port);
			out("bootstrap_look_up_per_user: kr "); outx((u32)kr); out(" port "); outx(port != 0); out("\n");
			return (kr != 0);
		}
		case 'r': {
			u32 mine = 0, found = 0;

			if (argc < 3 || mach_port_allocate(mach_task_self_, 1, &mine) != 0 || mach_port_insert_right(mach_task_self_, mine, mine, 20) != 0) return (2);
			kr = bootstrap_register2(bootstrap_port, argv[2], mine, 1);
			out("bootstrap_register2: kr "); outx((u32)kr); out("\n");
			kr = bootstrap_look_up(bootstrap_port, argv[2], &found);
			out("bootstrap_look_up of it: kr "); outx((u32)kr); out(" port "); outx(found != 0); out("\n");
			return (kr != 0);
		}
		}
	}
	if (argc > 2)
		kill(getpid(), 17);		/* SIGSTOP: a debugger attaches here */
	kr = bootstrap_look_up(bootstrap_port, argc > 1 ? argv[1] : "com.apple.bsd.dirhelper", &port);

	out("bootstrap_look_up: kr "); outx((u32)kr); out(" port "); outx(port); out("\n");
	return (kr != 0);
}
