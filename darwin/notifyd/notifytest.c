/* test client of notifyd: the notify(3) calls of libSystem, as a Mac program makes them */
typedef unsigned int u32;
typedef unsigned long u64;
extern int notify_register_check(const char *name, int *token);
extern int notify_check(int token, int *check);
extern int notify_post(const char *name);
extern int notify_set_state(int token, u64 state);
extern int notify_get_state(int token, u64 *state);
extern int notify_cancel(int token);
extern int shm_open(const char *, int, ...);
extern void *mmap(void *, unsigned long, int, int, int, long);
extern int usleep(unsigned int);
extern long write(int fd, const void *buf, unsigned long n);
typedef struct dispatch_queue_s *dispatch_queue_t;
typedef struct dispatch_semaphore_s *dispatch_semaphore_t;
extern dispatch_queue_t dispatch_get_global_queue(long id, unsigned long flags);
extern dispatch_semaphore_t dispatch_semaphore_create(long v);
extern long dispatch_semaphore_signal(dispatch_semaphore_t s);
extern long dispatch_semaphore_wait(dispatch_semaphore_t s, u64 when);
extern u64 dispatch_time(u64 when, long delta_ns);
extern int notify_register_dispatch(const char *name, int *token, dispatch_queue_t q, void (^block)(int));
static void out(const char *s) { unsigned long n = 0; while (s[n]) n++; write(1, s, n); }
static void outx(u64 v) { char b[17]; int i; for (i = 15; i >= 0; i--, v >>= 4) b[i] = "0123456789abcdef"[v & 15]; b[16] = 0; out(b); }
static int fails;
static void check(const char *what, int ok, u64 v) { out(ok ? "ok   " : "FAIL "); out(what); out(" = "); outx(v); out("\n"); if (!ok) fails++; }

int
main(int argc, char **argv)
{
	int tok = -1, c = -1;
	u64 st = 0;
	u32 r;

	if (argc > 2 && argv[1][0] == 'p') { notify_post(argv[2]); usleep(100000); return (0); }	/* notifytest post NAME */
	if (argc > 1 && argv[1][0] == 'l') {	/* notifytest listen: a check registration and then a dispatch registration of one name (AppKit's pair on the Services seed); another process posts */
		dispatch_semaphore_t sem = dispatch_semaphore_create(0);
		int c1 = -1, d1 = -1, i;

		notify_register_check("user.uid.0.com.pearos.test.seed", &c1); notify_get_state(c1, &st);
		notify_register_dispatch("user.uid.0.com.pearos.test.seed", &d1, dispatch_get_global_queue(0, 0), ^(int t) { (void)t; dispatch_semaphore_signal(sem); });
		out("listening\n");
		for (i = 0; i < 2; i++) { r = dispatch_semaphore_wait(sem, dispatch_time(0, 10000000000L)) == 0; check("block ran for a post of another process", r == 1, r); }
		return (fails != 0);
	}
	r = notify_register_check("com.pearos.test.one", &tok);
	check("notify_register_check", r == 0 && tok != -1, r);
	r = notify_check(tok, &c); check("first notify_check (a new registration reads as changed or not, both are valid)", r == 0, (u64)c);
	r = notify_check(tok, &c); check("second notify_check sees no change", r == 0 && c == 0, (u64)c);
	{
		int fd = shm_open("apple.shm.notification_center", 0);
		volatile u32 *m = fd >= 0 ? (volatile u32 *)mmap(0, 16384, 1, 1, fd, 0) : 0;

		check("own view of the page opens", fd >= 0 && (long)m != -1, (u64)fd);
		if (fd >= 0 && (long)m != -1) {
			out("page before: "); outx(m[0]); out(" "); outx(m[1]); out(" "); outx(m[2]); out("\n");
			notify_post("com.pearos.test.one");
			usleep(50000);
			out("page after:  "); outx(m[0]); out(" "); outx(m[1]); out(" "); outx(m[2]); out("\n");
		}
	}
	r = notify_post("com.pearos.test.one"); check("notify_post", r == 0, r);
	usleep(50000);			/* a post is a message without an answer: the daemon has to get to it */
	r = notify_check(tok, &c); check("notify_check after the post sees the change", r == 0 && c == 1, (u64)c);
	r = notify_check(tok, &c); check("and then no more", r == 0 && c == 0, (u64)c);
	r = notify_set_state(tok, 0x1234567890abcdefUL); check("notify_set_state", r == 0, r);
	r = notify_get_state(tok, &st); check("notify_get_state gives it back", r == 0 && st == 0x1234567890abcdefUL, st);
	r = notify_cancel(tok); check("notify_cancel", r == 0, r);
	{	/* notify_register_dispatch: what AppKit registers on the Services seed; the block has to run for every post */
		dispatch_semaphore_t sem = dispatch_semaphore_create(0);
		int d1 = -1, d2 = -1;

		r = notify_register_dispatch("com.pearos.test.dispatch", &d1, dispatch_get_global_queue(0, 0), ^(int t) { (void)t; dispatch_semaphore_signal(sem); });
		check("notify_register_dispatch", r == 0 && d1 != -1, r);
		r = notify_post("com.pearos.test.dispatch"); check("notify_post", r == 0, r);
		r = dispatch_semaphore_wait(sem, dispatch_time(0, 2000000000L)) == 0;
		check("the block ran after the post", r == 1, r);
		r = notify_register_dispatch("com.pearos.test.dispatch2", &d2, dispatch_get_global_queue(0, 0), ^(int t) { (void)t; dispatch_semaphore_signal(sem); });
		check("a second notify_register_dispatch", r == 0 && d2 != -1, r);
		notify_post("com.pearos.test.dispatch2");
		r = dispatch_semaphore_wait(sem, dispatch_time(0, 2000000000L)) == 0;
		check("the second block ran after its post", r == 1, r);
		notify_cancel(d1); notify_cancel(d2);
	}
	out(fails ? "notifytest: FAILED\n" : "notifytest: all ok\n");
	return (fails != 0);
}
