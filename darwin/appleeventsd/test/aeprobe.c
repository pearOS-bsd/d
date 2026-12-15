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
/* raw XPC, for the commands that the probe sends itself (modes lookup and ent: what the daemon answers) */
typedef void *xo;
extern xo xpc_connection_create_mach_service(const char *, void *, unsigned long);
extern void xpc_connection_set_event_handler(xo, void (^)(xo));
extern void xpc_connection_resume(xo);
extern xo xpc_connection_send_message_with_reply_sync(xo, xo);
extern xo xpc_dictionary_create(const char *const *, xo *, unsigned long);
extern void xpc_dictionary_set_int64(xo, const char *, long long);
extern void xpc_dictionary_set_string(xo, const char *, const char *);
extern void xpc_dictionary_set_data(xo, const char *, const void *, unsigned long);
extern void xpc_dictionary_set_uint64(xo, const char *, unsigned long long);
extern char *xpc_copy_description(xo);
extern int task_info(unsigned int, int, void *, unsigned int *);
extern unsigned int mach_task_self_;
extern char *getenv(const char *);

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
	if (argc > 1 && argv[1][0] == 'e') {		/* ent: command 600 (copy the entitlements of a process) with our own audit token */
		unsigned int tok[8], n = 8;
		const char *svc = getenv("__APPLEEVENTSSERVICENAME");
		xo c = xpc_connection_create_mach_service(svc ? svc : "com.apple.coreservices.appleevents", 0, 2), m, rp;
		char *d;

		xpc_connection_set_event_handler(c, ^(xo e) { (void)e; });
		xpc_connection_resume(c);
		task_info(mach_task_self_, 15 /* TASK_AUDIT_TOKEN */, tok, &n);
		m = xpc_dictionary_create(0, 0, 0);
		xpc_dictionary_set_int64(m, "command", 600);
		xpc_dictionary_set_data(m, "token", tok, 32);
		rp = xpc_connection_send_message_with_reply_sync(c, m);
		d = xpc_copy_description(rp);
		printf("ent reply: %s\n", d);
		return 0;
	}
	aeInitializeFromHIToolbox(table);
	if (argc > 1 && argv[1][0] == 'r') {
		int secs = argc > 2 ? atoi(argv[2]) : 20, i;

		printf("recv pid %d: install odoc = %d\n", getpid(), AEInstallEventHandler('aevt', 'odoc', handler, (long)"odoc", 0));
		AEInstallEventHandler('aevt', 'abtm', handler, (long)"abtm", 0);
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
