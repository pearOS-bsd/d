/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * wstest: a client of wsbridge (com.apple.windowserver.active) written against the Mach and socket calls of libSystem only.  It plays two parts:
 * the client (SkyLight's MIG messages: 29000 GetCoreGraphicsServerVersion, 29010 GetSessionPort) and, in a child process, a stand-in for WindowServer
 * on the socket /tmp/WindowServer.sock (SOCK_SEQPACKET, the wsbsd wire of wsbsd/docs/SPEC-SLS-WIRE.md: a hello of 28 bytes, then each request as the Mach message
 * itself, each answer the Mach message of the reply).  The stand-in is only a witness that the bridge carries the bytes: it answers 29000 with the version 0x1234
 * and does not answer the other ids' content.  Checks:
 *   1. no WindowServer on the socket: the bridge answers with the MIG error (id + 100, size 36, code -303 MIG_BAD_ID)
 *   2. a WindowServer there: the answer of the stand-in comes back as the reply, unchanged (id 29100, retcode 0, version 0x1234)
 *   3. the hello that the bridge sends first names the pid of the client (0x50494400, pid): the stand-in answers 0xbad if it does not
 *   wstest   exit 0 = all three hold
 */
typedef unsigned int u32;
extern u32 bootstrap_port, mach_task_self_;
extern int bootstrap_look_up(u32 bp, const char *name, u32 *port);
extern int mach_msg(void *msg, int opt, u32 ssz, u32 rsz, u32 rname, u32 to, u32 notify);
extern int mach_port_allocate(u32 task, u32 right, u32 *name);
extern long write(int fd, const void *buf, unsigned long n);
extern int socket(int d, int t, int p);
extern int bind(int s, const void *name, unsigned int len);
extern int listen(int s, int n);
extern int accept(int s, void *name, unsigned int *len);
extern long recv(int s, void *buf, unsigned long len, int flags);
extern long send(int s, const void *buf, unsigned long len, int flags);
extern int close(int fd);
extern int fork(void);
extern int waitpid(int pid, int *st, int opts);
extern int unlink(const char *p);
extern void _exit(int);
extern int getpid(void);
extern int kill(int, int);

#define SOCK "/tmp/WindowServer.sock"
static void out(const char *s) { unsigned long n = 0; while (s[n]) n++; write(1, s, n); }
static void num(unsigned long v) { char b[24]; int i = 23; b[i] = 0; do { b[--i] = '0' + v % 10; v /= 10; } while (v); out(b + i); }
static void hex(unsigned long v) { char b[20]; int i = 19; b[i] = 0; do { b[--i] = "0123456789abcdef"[v & 15]; v >>= 4; } while (v); out("0x"); out(b + i); }

struct sa { unsigned char len, family; char path[104]; };
static int listen_sock(void)
{
	struct sa a; int fd; unsigned k;
	for (k = 0; k < sizeof a; k++) ((char *)&a)[k] = 0;
	for (k = 0; SOCK[k]; k++) a.path[k] = SOCK[k];
	a.len = sizeof a; a.family = 1;
	unlink(SOCK);
	fd = socket(1, 5, 0);
	if (fd < 0 || bind(fd, &a, sizeof a) != 0 || listen(fd, 4) != 0) return -1;
	return fd;
}

/* the stand-in: takes the connection, reads the hello (it must name the pid of the client, WANT) and answers each request; with a wrong hello the version it answers is 0xbad */
static void fake_ws(int ls, u32 want)
{
	static u32 b[256];
	int c = accept(ls, 0, 0), hello_ok = 0;
	long n;

	if (c < 0) _exit(90);
	for (;;) {
		u32 r[10]; int i;

		n = recv(c, b, sizeof b, 0);
		if (n <= 0) _exit(0);
		if (n == 28 && b[5] == 0x50494400) { hello_ok = b[6] == want; continue; }
		for (i = 0; i < 10; i++) r[i] = 0;
		r[1] = 40; r[5] = b[5] + 100; r[7] = 1; r[9] = hello_ok ? 0x1234 : 0xbad;	/* header (bits and ports are the bridge's to set), NDR, retcode 0, the version */
		send(c, r, 40, 0);
	}
}

static int ask(u32 svc, u32 rport, u32 id, u32 *m)
{
	int i;
	for (i = 0; i < 64; i++) m[i] = 0;
	m[0] = 0x1513; m[1] = 32; m[2] = svc; m[3] = rport; m[5] = id; m[7] = 1;
	return mach_msg(m, 1 | 2 | 0x100, 32, 256, rport, 5000, 0);
}

int main(void)
{
	static u32 m[64];
	u32 svc = 0, rport = 0;
	int kr, bad = 0, ls, pid, st = 0;
	u32 self;

	unlink(SOCK);
	if ((kr = bootstrap_look_up(bootstrap_port, "com.apple.windowserver.active", &svc)) != 0) { out("look-up failed "); num((unsigned)kr); out("\n"); return 1; }
	mach_port_allocate(mach_task_self_, 1, &rport);
	kr = ask(svc, rport, 29000, m);
	out("no window server: kr "); num((unsigned)kr); out(" id "); num(m[5]); out(" size "); num(m[1]); out(" code "); out(m[8] == (u32)-303 ? "-303" : "other"); out("\n");
	if (kr != 0 || m[5] != 29100 || m[1] != 36 || m[8] != (u32)-303) bad = 1;
	if ((ls = listen_sock()) < 0) { out("cannot listen on " SOCK "\n"); return 1; }
	self = (u32)getpid();
	if ((pid = fork()) == 0) fake_ws(ls, self);
	kr = ask(svc, rport, 29000, m);
	out("GetCoreGraphicsServerVersion (29000): kr "); num((unsigned)kr); out(" id "); num(m[5]); out(" size "); num(m[1]); out(" retcode "); num(m[8]); out(" version "); hex(m[9]); out("\n");
	if (kr != 0 || m[5] != 29100 || m[1] != 40 || m[8] != 0 || m[9] != 0x1234) bad = 1;
	kr = ask(svc, rport, 29010, m);
	out("GetSessionPort (29010): kr "); num((unsigned)kr); out(" id "); num(m[5]); out(" size "); num(m[1]); out(" version "); hex(m[9]); out("\n");
	if (kr != 0 || m[5] != 29110 || m[9] != 0x1234) bad = 1;
	close(ls);
	kill(pid, 15);
	waitpid(pid, &st, 0);
	unlink(SOCK);
	out(bad ? "FAILED\n" : "ALL PASSED\n");
	return bad;
}
