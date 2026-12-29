/* SPDX-License-Identifier: BSD-2-Clause
 * FSReservation through Apple's own CarbonCore (FSReservationCreateWithPath / Acquire / Relinquish): the same output against Apple's coreservicesd and
 * against ours is the test of factory 6 (FSReservationCacheable).  Run by path, no arguments; prints one line per call, process ids as "me" or "other". */
typedef const void *ref;
extern int printf(const char *fmt, ...);
extern int fflush(void *);
extern int execv(const char *path, char *const argv[]);
extern int fork(void);
extern int waitpid(int pid, int *st, int opts);
extern int getpid(void);
extern void _exit(int);
extern int usleep(unsigned);
extern ref CFStringCreateWithCString(ref alloc, const char *s, unsigned enc);
extern ref CFDictionaryGetValue(ref d, ref k);
extern long CFDictionaryGetCount(ref d);
extern long CFArrayGetCount(ref a);
extern ref CFArrayGetValueAtIndex(ref a, long i);
extern int CFNumberGetValue(ref n, long type, void *v);
extern long CFErrorGetCode(ref e);
extern ref CFErrorCopyUserInfo(ref e);
extern ref CFErrorGetDomain(ref e);
extern int CFStringGetCString(ref s, char *b, long n, unsigned enc);
extern ref FSReservationCreateWithPath(ref alloc, ref path);
extern int FSReservationAcquire(ref r, unsigned type, ref info, ref *err, unsigned long flags);
extern int FSReservationRelinquish(ref r);

#define UTF8 0x08000100u

static ref
make(const char *path)
{
	return (FSReservationCreateWithPath(0, CFStringCreateWithCString(0, path, UTF8)));
}

static void
acquire(const char *what, ref r, unsigned type)
{
	ref err = 0;
	int st = FSReservationAcquire(r, type, 0, &err, 0);

	printf("%s: acquire type %u: %d", what, type, st);
	if (err) {
		ref info = CFErrorCopyUserInfo(err), a = info ? CFDictionaryGetValue(info, CFStringCreateWithCString(0, "kFSReservationPidArray", UTF8)) : 0;
		char dom[64] = "";
		long i, n = a ? CFArrayGetCount(a) : -1;

		CFStringGetCString(CFErrorGetDomain(err), dom, sizeof dom, UTF8);
		printf(", error %s %ld, %ld keys, pids", dom, CFErrorGetCode(err), info ? CFDictionaryGetCount(info) : -1);
		for (i = 0; i < n; i++) {
			int pid = 0;

			CFNumberGetValue(CFArrayGetValueAtIndex(a, i), 9, &pid);
			printf(" %s", pid == getpid() ? "me" : "other");
		}
	}
	printf("\n");
}

int
main(int argc, char **argv)
{
	ref a, b, c, d;
	int child, st = 0;

	/* a process that exits with a reservation it never gave up: before the parent touches CarbonCore */
	if (argc > 1) {					/* the child: a fresh program (CarbonCore does not work after a bare fork) */
		acquire("child", make("/tmp/csd-resv-child"), 2);
		return (0);
	}
	if ((child = fork()) == 0) {
		char *av[] = { argv[0], "child", 0 };

		execv(argv[0], av);
		_exit(1);
	}
	waitpid(child, &st, 0);
	usleep(500000);
	acquire("after the child", make("/tmp/csd-resv-child"), 2);

	a = make("/tmp/csd-resv-a"); b = make("/tmp/csd-resv-a"); c = make("/tmp/csd-resv-a"); d = make("/tmp/csd-resv-a");
	acquire("A", a, 2);
	acquire("B against exclusive", b, 1);
	acquire("C against exclusive", c, 2);
	acquire("other name", make("/tmp/csd-resv-A"), 2);
	printf("A: relinquish: %d\n", FSReservationRelinquish(a));
	printf("A: relinquish again: %d\n", FSReservationRelinquish(a));
	acquire("B", b, 1);
	acquire("C shared too", c, 1);
	acquire("D against two shared", d, 2);
	acquire("B twice", b, 1);
	printf("B: relinquish: %d\n", FSReservationRelinquish(b));
	printf("C: relinquish: %d\n", FSReservationRelinquish(c));
	acquire("D", d, 2);
	acquire("type 0", make("/tmp/csd-resv-t"), 0);
	acquire("type 3", make("/tmp/csd-resv-t"), 3);
	return (0);
}
