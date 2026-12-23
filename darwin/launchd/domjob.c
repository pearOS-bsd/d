/* a job for the domain tests: checks in the Mach service NAME (argv[1]) with its launchd and writes "NAME pid P uid U check-in kr K manager M" to the file argv[2], then waits for messages.
 * The test (test/domains.sh) reads the file: a job that was started by a launchd and found its own check-in served by that launchd is what "each launchd serves its own jobs" means. */
typedef unsigned int u32;
extern u32 bootstrap_port, mach_task_self_;
extern int bootstrap_check_in(u32 bp, const char *name, u32 *port);
extern void *vproc_swap_string(void *v, int key, const char *in, char **out);
extern int mach_msg(void *msg, int option, u32 send_size, u32 rcv_size, u32 rcv_name, u32 timeout, u32 notify);
extern int getpid(void);
extern int getuid(void);
extern int open(const char *path, int flags, ...);
extern long write(int fd, const void *buf, unsigned long n);
extern int close(int fd);
static char buf[512]; static int bn;
static void put(const char *s) { while (*s && bn < 500) buf[bn++] = *s++; }
static void putd(long v) { char b[24]; int n = 23; b[n] = 0; if (v == 0) b[--n] = '0'; for (; v > 0; v /= 10) b[--n] = (char)('0' + v % 10); put(b + n); }
static void putx(u32 v) { char b[9]; int i; for (i = 7; i >= 0; i--, v >>= 4) b[i] = "0123456789abcdef"[v & 15]; b[8] = 0; put(b); }
int
main(int argc, char **argv)
{
	u32 port = 0; int kr, fd; char *mgr = 0; static char msg[4096];

	if (argc < 3) return (2);
	kr = bootstrap_check_in(bootstrap_port, argv[1], &port);
	vproc_swap_string(0, 6, 0, &mgr);
	put(argv[1]); put(" pid "); putd(getpid()); put(" uid "); putd(getuid()); put(" check-in kr "); putx((u32)kr); put(" manager "); put(mgr ? mgr : "(none)"); put("\n");
	fd = open(argv[2], 0x1 | 0x200 | 0x400, 0644);
	if (fd >= 0) { write(fd, buf, (unsigned long)bn); close(fd); }
	for (;;)
		mach_msg(msg, 2 | 4 | 0x100, 0, sizeof(msg), port, 1000, 0);
}
