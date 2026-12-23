/* bsexec: run a program in another bootstrap domain, as `launchctl bsexec PID cmd` and `launchctl asuser UID cmd` do on a Mac.  The bootstrap port is a special port of the task, inherited by
 * what the program starts (fork, exec), so a program that takes the port of another domain and executes the command moves the whole command into that domain.
 *   bsexec -p PID cmd args...   the domain of the process PID (task_for_pid + task_get_special_port: for the same user or root)
 *   bsexec -u UID cmd args...   user/UID of the launchd that this process is in (bootstrap_look_up_per_user: root, or the own uid)
 *   bsexec -r cmd args...       the root domain of that launchd (bootstrap_get_root) */
typedef unsigned int u32;
extern u32 bootstrap_port, mach_task_self_;
extern int task_for_pid(u32 task, int pid, u32 *t);
extern int task_get_special_port(u32 task, int which, u32 *port);
extern int task_set_special_port(u32 task, int which, u32 port);
extern int bootstrap_look_up_per_user(u32 bp, const char *name, unsigned uid, u32 *port);
extern int bootstrap_get_root(u32 bp, u32 *root);
extern int execvp(const char *file, char *const argv[]);
extern long write(int fd, const void *buf, unsigned long n);
static void out(const char *s) { unsigned long n = 0; while (s[n]) n++; write(2, s, n); }
static void outx(u32 v) { char b[9]; int i; for (i = 7; i >= 0; i--, v >>= 4) b[i] = "0123456789abcdef"[v & 15]; b[8] = 0; out(b); }
int
main(int argc, char **argv)
{
	u32 bp = 0, t = 0;
	int kr, k, v = 0, cmd = 3;
	const char *a;

	if (argc < 3 || argv[1][0] != '-') { out("usage: bsexec -p PID | -u UID | -r  cmd [args]\n"); return (2); }
	if (argv[1][1] == 'r') cmd = 2;
	if (argv[1][1] != 'r' && argc < 4) { out("usage: bsexec -p PID | -u UID | -r  cmd [args]\n"); return (2); }
	a = argc > 2 ? argv[2] : "0";
	for (k = 0; a[k] >= '0' && a[k] <= '9'; k++) v = v * 10 + (a[k] - '0');
	switch (argv[1][1]) {
	case 'p':
		if ((kr = task_for_pid(mach_task_self_, v, &t)) != 0 || (kr = task_get_special_port(t, 4, &bp)) != 0) { out("bsexec: no bootstrap port of that process: kr "); outx((u32)kr); out("\n"); return (1); }
		break;
	case 'u':
		if ((kr = bootstrap_look_up_per_user(bootstrap_port, 0, (unsigned)v, &bp)) != 0) { out("bsexec: no such user domain: kr "); outx((u32)kr); out("\n"); return (1); }
		break;
	case 'r':
		if ((kr = bootstrap_get_root(bootstrap_port, &bp)) != 0) { out("bsexec: no root domain: kr "); outx((u32)kr); out("\n"); return (1); }
		break;
	default:
		return (2);
	}
	if ((kr = task_set_special_port(mach_task_self_, 4, bp)) != 0) { out("bsexec: cannot set the bootstrap port: kr "); outx((u32)kr); out("\n"); return (1); }
	execvp(argv[cmd == 2 ? 2 : 3], argv + (cmd == 2 ? 2 : 3));
	out("bsexec: cannot execute "); out(argv[cmd == 2 ? 2 : 3]); out("\n");
	return (127);
}
