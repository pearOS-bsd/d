/* coreservicesd for pearOS: the CarbonCore server of macOS 26.7.2 (/System/Library/CoreServices/coreservicesd, Mach service com.apple.CoreServices.coreservicesd,
 * job com.apple.coreservicesd).  It is NOT the Launch Services daemon: lsd and launchservicesd serve the Launch Services database and the open requests (LaunchServices repo);
 * coreservicesd serves CarbonCore: the per-user session, the shared FileIDTree "universe" (volume ids), the shared cache and the seeds.
 * Wire (MIG, decompiled from CarbonCore 26.7.2, research/docs/COREServicesD-WIRE.md): four subsystems on the one service,
 *   SharedCacheSession 10010-10019 (GetSessionUID, Cacheable*, FindService), SharedCache 10050-10054 (checkin, status, universe map/disconnect/init),
 *   CSSeed 13004-13008, FileIDTreeStorageServer 17020-17039.
 * Done here: 10050 check-in, 10010, 10019, 10053, and the failure answers Apple gives for 10052 / 10054 (flag 0); every other id gets no reply, like Apple's.
 * Written from the wire and from the decompiled behaviour, no Apple code.  Usage: coreservicesd [SERVICE-NAME] (default com.apple.CoreServices.coreservicesd); CSD_LOG=1 logs requests. */
typedef unsigned int u32;
typedef unsigned long u64;
typedef unsigned char u8;
extern u32 bootstrap_port;
extern int bootstrap_check_in(u32 bp, const char *name, u32 *port);
extern int mach_msg(void *msg, int opt, u32 ssz, u32 rsz, u32 rname, u32 to, u32 notify);
extern long write(int fd, const void *buf, unsigned long n);
extern int mach_port_allocate(u32 task, u32 right, u32 *name);
extern int mach_port_insert_member(u32 task, u32 name, u32 pset);
extern char *getenv(const char *);
extern void mach_msg_destroy(void *msg);
extern u32 mach_task_self_;

#define RCV_OPT (2 | 0x100000 | 0x03000000)	/* receive, large, audit trailer */
#define NSESS 256
static struct { u32 uid, port; } sess[NSESS];
static u32 pset;
static int logon;

static void out(const char *s) { unsigned long n = 0; while (s[n]) n++; write(2, s, n); }
static void hex(u64 v, int digits) { char b[20]; int i; for (i = 0; i < digits; i++) b[i] = "0123456789abcdef"[(v >> (4 * (digits - 1 - i))) & 15]; b[digits] = 0; out(b); }
static int streq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }

static u32 *
reply_simple(u32 *r, u32 *q, u32 size, int kr)	/* header + NDR + return code, the rest zero */
{
	u32 i;

	for (i = 0; i < size / 4 + 2; i++) r[i] = 0;
	r[0] = 0x12; r[1] = size; r[2] = q[2]; r[5] = q[5] + 100;
	r[7] = 1; r[8] = (u32)kr;
	return (r);
}

static u32
session_for_uid(u32 uid)
{
	int i;
	u32 p = 0;

	for (i = 0; i < NSESS; i++) if (sess[i].port && sess[i].uid == uid) return (sess[i].port);
	for (i = 0; i < NSESS; i++) if (!sess[i].port) {
		if (mach_port_allocate(mach_task_self_, 1, &p) != 0) return (0);
		mach_port_insert_member(mach_task_self_, p, pset);
		sess[i].uid = uid; sess[i].port = p;
		return (p);
	}
	return (0);
}

static int
session_uid(u32 port, u32 *uid)
{
	int i;

	for (i = 0; i < NSESS; i++) if (sess[i].port == port) { *uid = sess[i].uid; return (1); }
	return (0);
}

int
main(int argc, char **argv)
{
	static u32 buf[2048];
	u32 port = 0, rep[16], i;
	const char *name = argc > 1 ? argv[1] : "com.apple.CoreServices.coreservicesd";
	int kr;

	logon = getenv("CSD_LOG") != 0;
	kr = bootstrap_check_in(bootstrap_port, name, &port);
	if (kr != 0) { out("coreservicesd: check-in failed "); hex((u32)kr, 8); out("\n"); return (1); }
	mach_port_allocate(mach_task_self_, 3, &pset);
	mach_port_insert_member(mach_task_self_, port, pset);
	for (;;) {
		u32 id, *trailer, uid, pid, local, size;

		if (mach_msg(buf, RCV_OPT, 0, sizeof(buf), pset, 0, 0) != 0) continue;
		id = buf[5]; size = buf[1]; local = buf[3];
		trailer = buf + ((size + 3) & ~3u) / 4;
		uid = trailer[6]; pid = trailer[10];		/* audit token: euid = val[1], pid = val[5] (trailer: type, size, seqno, sender x2, then the token) */
		if (logon) { out("csd: id "); hex(id, 8); out(" size "); hex(size, 8); out(" uid "); hex(uid, 8); out(" pid "); hex(pid, 8); out("\n"); }
		if (buf[2] == 0) continue;
		switch (id) {
		case 10050: {				/* ServerCheckin: the session of the caller's uid as a send right; flag 1 */
			u32 sp = session_for_uid(uid);

			if (!sp) { mach_msg_destroy(buf); continue; }
			for (i = 0; i < 16; i++) rep[i] = 0;
			rep[0] = 0x80000012; rep[1] = 0x38; rep[2] = buf[2]; rep[5] = id + 100;
			rep[6] = 1; rep[7] = sp; rep[9] = 0x00140000;	/* one port descriptor, MAKE_SEND */
			rep[11] = 1; rep[12] = 0x10002; rep[13] = 1;	/* NDR, the session options (SCSession's 0x10002 of a server session), flag 1 */
			mach_msg(rep, 1, 0x38, 0, 0, 0, 0);
			continue;
		}
		case 10010: {				/* GetSessionUID(session port): the uid of the session */
			u32 su = 0;

			reply_simple(rep, buf, 0x28, 0);
			if (session_uid(local, &su)) rep[9] = su;
			break;
		}
		case 10019: {				/* FindService(name, version): 0 for a service this daemon has, -50 else */
			const char *n = (const char *)(buf + 9);

			reply_simple(rep, buf, 0x28, 0);
			rep[9] = (streq(n, "FileIDTreeStorage") || streq(n, "CSSeed")) ? 0 : (u32)-50;
			break;
		}
		case 10053:				/* UniverseDisconnect: flag 0 (this client has no universe connection) */
			reply_simple(rep, buf, 0x28, 0); break;
		case 10052:				/* UniverseMapSharedSegment: flag 0, Apple's answer when the segment cannot be mapped */
			reply_simple(rep, buf, 0x28, 0); break;
		case 10054:				/* UniverseInitializeConnection: client address 0, flag 0 (Apple's answer when no universe can be shared) */
			reply_simple(rep, buf, 0x30, 0); break;
		default:				/* no reply, as Apple's (the kernel sends the caller a send-once notification, id 71, when the right is destroyed) */
			mach_msg_destroy(buf); continue;
		}
		mach_msg(rep, 1, rep[1], 0, 0, 0, 0);
	}
}
