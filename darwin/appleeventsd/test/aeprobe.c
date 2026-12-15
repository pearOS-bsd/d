/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * aeprobe: two processes that use Apple's AE.framework (from the dyld cache) to send an Apple Event from one to the other.
 *   aeprobe recv [SECONDS]            checks in, installs a handler for 'aevt'/'odoc', prints "GOT odoc" when it arrives
 *   aeprobe send PID                  sends 'aevt'/'odoc' to the process PID (typeKernelProcessID), prints the status
 *   aeprobe sendsys                   sends 'aevt'/'abtm' to the system process (PSN {0, kSystemProcess})
 * Build (FreeBSD or Mac): sh ../../common/build-objc.sh out/aeprobe test/aeprobe.c   (symbols bind at run time)
 */
typedef unsigned int u32;
typedef struct { u32 type; void *data; } AEDesc;
typedef int (*Handler)(const AEDesc *ev, AEDesc *reply, long refcon);

extern int printf(const char *, ...);
extern int fflush(void *);
extern void *dlopen(const char *, int);
extern int atoi(const char *);
extern int getpid(void);
extern void *CFRunLoopGetCurrent(void);
extern int CFRunLoopRunInMode(void *mode, double sec, unsigned char ret);
extern void *kCFRunLoopDefaultMode;
extern int AECreateDesc(u32 type, const void *p, long n, AEDesc *d);
extern int AECreateAppleEvent(u32 cls, u32 id, const AEDesc *target, short retid, long txn, AEDesc *ev);
extern int AEInstallEventHandler(u32 cls, u32 id, Handler h, long refcon, unsigned char sys);
extern int AESendMessage(const AEDesc *ev, AEDesc *reply, int mode, long timeout);
extern void aeInitializeFromHIToolbox(void *table);

static int got;

static int
handler(const AEDesc *ev, AEDesc *reply, long refcon)
{
	(void)ev; (void)reply;
	got++;
	printf("GOT %s\n", (const char *)refcon);
	fflush(0);
	return 0;
}

int
main(int argc, char **argv)
{
	unsigned int table[0xe0 / 4] = { 1 };
	AEDesc target, ev, reply = { 0, 0 };
	int r;

	dlopen("/System/Library/Frameworks/CoreServices.framework/CoreServices", 2);
	aeInitializeFromHIToolbox(table);
	if (argc > 1 && argv[1][0] == 'r') {
		int secs = argc > 2 ? atoi(argv[2]) : 20, i;

		printf("recv pid %d: install odoc = %d\n", getpid(), AEInstallEventHandler('aevt', 'odoc', handler, (long)"odoc", 0));
		fflush(0);
		for (i = 0; i < secs * 10 && !got; i++) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, 0);
		printf("recv done, got %d\n", got);
		return got ? 0 : 1;
	}
	if (argc > 1 && argv[1][0] == 's') {
		if (argv[1][1] == 'e' && argv[1][2] == 'n' && argv[1][3] == 'd' && argv[1][4] == 's') {
			unsigned int psn[2] = { 0, 1 };	/* kSystemProcess */

			AECreateDesc('psn ', psn, 8, &target);
			r = AECreateAppleEvent('aevt', 'abtm', &target, -1, 0, &ev);
		} else {
			int pid = argc > 2 ? atoi(argv[2]) : 0;

			AECreateDesc('kpid', &pid, 4, &target);
			r = AECreateAppleEvent('aevt', 'odoc', &target, -1, 0, &ev);
		}
		printf("create = %d\n", r);
		r = AESendMessage(&ev, &reply, 1 /* kAENoReply */, 5 * 60);
		printf("AESendMessage = %d\n", r);
		return r != 0;
	}
	return 2;
}
