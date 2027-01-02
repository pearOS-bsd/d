/*
 * launchd for pearOS: a Mach-O program (built with clang and ld64.lld, linked against the libSystem of the Mac, with no header of Apple's) that serves the bootstrap
 * port of the system, like the launchd of a Mac: it makes a port, sets it as its own bootstrap port (the kernel hands it to every task that has none) and answers the
 * XPC requests that libxpc sends there.  License: BSD (own code; the protocol was read from the messages that libxpc sends).
 *
 * The XPC message: the header of Mach (24 bytes), for a complex message the descriptors, and then "CPX@", the version 5 and a dictionary: the type 0xf000, its size, the
 * count of entries and for each entry the key (a C string padded to 4) and the value (the type word and the data).
 */
typedef unsigned int u32;
typedef unsigned long u64;
typedef long i64;

/* the time functions of libSystem that caltime.h uses (no header of Apple's here) */
typedef long time_t;
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; long tm_gmtoff; char *tm_zone; };
extern struct tm *localtime_r(const time_t *t, struct tm *tm);
extern time_t mktime(struct tm *tm);
#include "caltime.h"
#include "sup.h"
extern u64 mach_absolute_time(void);
extern int mach_timebase_info(u32 info[2]);
extern void *opendir(const char *path) __asm("_opendir$INODE64");
extern void *readdir(void *dir) __asm("_readdir$INODE64");
extern int closedir(void *dir);

extern u32 mach_task_self_;
extern int mach_msg(void *msg, int option, u32 send_size, u32 rcv_size, u32 rcv_name, u32 timeout, u32 notify);
extern int mach_port_allocate(u32 task, u32 right, u32 *name);
extern int mach_port_insert_right(u32 task, u32 name, u32 poly, u32 poly_poly);
extern int mach_port_type(u32 task, u32 name, u32 *ptype);
extern int task_set_special_port(u32 task, int which, u32 port);
extern int task_get_special_port(u32 task, int which, u32 *port);
extern long write(int fd, const void *buf, unsigned long n);
extern int getpid(void);
extern unsigned int getuid(void);
extern int kill(int pid, int sig);
extern int posix_spawn(int *pid, const char *path, const void *fa, const void *attr, char *const argv[], char *const envp[]);
extern u32 mach_host_self(void);
extern int host_set_special_port(u32 host, int which, u32 port);	/* MachServices <name> { HostSpecialPort N }: the kernel reaches the job by the number */
extern int mach_port_move_member(u32 task, u32 member, u32 after);
extern int mkdir(const char *path, unsigned short mode);
extern int mkdirat(int fd, const char *path, unsigned short mode);
extern int openat(int fd, const char *path, int flags, ...);
extern int fchown(int fd, unsigned int uid, unsigned int gid);
extern int fchmod(int fd, unsigned short mode);
extern int fileport_makefd(u32 port);
extern int fstatfs_inode64(int fd, void *buf) __asm("_fstatfs$INODE64");
extern int *__error(void);
extern int mach_port_deallocate(u32 task, u32 name);
extern int chown(const char *path, unsigned int uid, unsigned int gid);
extern unsigned long time(void *t);
extern int chmod(const char *path, unsigned short mode);
extern void exit(int);
extern int open(const char *path, int flags, ...);
extern long read(int fd, void *buf, unsigned long n);
extern int posix_spawn_file_actions_init(void **fa);
extern int posix_spawn_file_actions_addopen(void **fa, int fd, const char *path, int oflag, unsigned short mode);
extern int posix_spawn_file_actions_destroy(void **fa);
extern int wait4(int pid, int *status, int options, void *rusage);
extern int unlink(const char *path);
extern int close(int fd);
extern int access(const char *path, int mode);
extern int mach_port_destroy(u32 task, u32 name);
extern int mach_port_request_notification(u32 task, u32 name, int id, u32 sync, u32 notify, u32 disp, u32 *previous);
extern int sysctlbyname(const char *name, void *oldp, unsigned long *oldlenp, void *newp, unsigned long newlen);

#define	MACH_SEND_MSG	1
#define	MACH_RCV_MSG	2
#define	MACH_RCV_LARGE	4
#define	MACH_MSG_TIMEOUT_NONE	0

struct hdr { u32 bits, size, remote, local, voucher, id; };

static void
out(const char *s)
{
	unsigned long n = 0;

	while (s[n])
		n++;
	write(2, s, n);
}

static void
outx(u32 v)
{
	char b[9];
	int i;

	for (i = 7; i >= 0; i--, v >>= 4)
		b[i] = "0123456789abcdef"[v & 15];
	b[8] = 0;
	out(b);
}

static union { struct hdr h; char raw[65536]; } rq, rp;
#define	LOAD_ID	0x70656172u		/* the request of `launchd -l` (ours; not a message of the Mac) */
static int loading;			/* jobs are added by it: what is loaded already stays as it is */
/* a message that does not fit rq (MACH_RCV_TOO_LARGE with MACH_RCV_LARGE leaves it queued, as XNU does): it is taken off the queue here, so that the ports behind it are served */
static union { struct hdr h; char raw[1 << 20]; } big;

extern char ***_NSGetEnviron(void);
extern int dup2(int, int);
static int shutting_down;		/* process 1 shuts down: no job starts again */

/* the dictionary of a request: the position of the XPC data (after "CPX@"), or 0 */
static u32
xpc_start(const struct hdr *h)
{
	u32 off = 24, *w = (u32 *)h;

	if (h->bits & 0x80000000u)
		off += 4 + 12 * w[6];			/* the count of descriptors and the descriptors (ports: 12 bytes) */
	if (off + 16 <= h->size && w[off / 4] == 0x40585043)
		return (off);
	return (0);
}

/* debugging: the keys of the dictionary with the types and the small values */
static void
xpc_dump(const struct hdr *h, u32 start)
{
	const u32 *w = (const u32 *)h;
	u32 count = w[start / 4 + 4], p = start / 4 + 5, i, n, t;
	const char *k;

	for (i = 0; i < count && p * 4 < h->size; i++) {
		k = (const char *)&w[p];
		for (n = 0; k[n]; n++)
			;
		out("launchd:     "); out(k); out(" type "); outx(w[p + (n + 4) / 4]);
		p += (n + 4) / 4;
		t = w[p] >> 12;
		if (t == 3 || t == 4 || t == 2) { out(" = "); outx(w[p + 2]); out("/"); outx(w[p + 1]); }
		if (t == 9) { out(" = "); out((const char *)&w[p + 2]); }
		out("\n");
		switch (t) {
		case 0x2: p += 2; break;
		case 0x3: case 0x4: case 0x5: case 0x6: p += 3; break;
		case 0xa: p += 5; break;
		case 0x9: case 0x8: p += 2 + (w[p + 1] + 3) / 4; break;
		case 0xd: p += 1; break;
		default: return;
		}
	}
}

static int
same(const char *a, const char *b)
{
	while (*a && *a == *b)
		a++, b++;
	return (*a == *b);
}

/* the value of the key in the dictionary (one level): the pointer to the type word, or 0 */
static const u32 *
xpc_find(const struct hdr *h, u32 start, const char *key)
{
	const u32 *w = (const u32 *)h;
	u32 count = w[start / 4 + 4], p = start / 4 + 5, i, n;
	const char *k;

	for (i = 0; i < count && p * 4 < h->size; i++) {
		k = (const char *)&w[p];
		for (n = 0; k[n]; n++)
			;
		if (same(k, key))
			return (&w[p + (n + 4) / 4]);
		p += (n + 4) / 4;				/* the key with its NUL, padded */
		switch (w[p] >> 12) {
		case 0x2: p += 2; break;			/* bool: the type word and 4 bytes */
		case 0x3: case 0x4: case 0x5: case 0x6: p += 3; break;
		case 0xa: p += 5; break;			/* uuid */
		case 0x9: case 0x8: p += 2 + (w[p + 1] + 3) / 4; break;
		case 0xd: p += 1; break;
		default: return (0);
		}
	}
	return (0);
}

/*
 * The answers.  Every answer is a dictionary; the ones for a requester that the launchd must vouch for carry "req_pid" and "rec_execcnt" (the pid and the exec count of the
 * requester, from the audit token of the request): libxpc checks them when the answer comes from a user 0 (_xpc_domain_routine_authenticate).
 */
static u32 *xw;			/* the message that is being built */
static u32 xn;			/* its size in words */
static u32 xcount, xsizeat, xcountat;

static void
xbegin(const struct hdr *q, int ndesc)
{
	xw = (u32 *)&rp.h;
	rp.h.bits = ndesc ? 0x80000012u : 0x12;		/* MACH_MSG_TYPE_MOVE_SEND_ONCE for the remote port; complex if there are descriptors */
	rp.h.remote = q->remote;
	rp.h.local = 0;
	rp.h.voucher = 0;
	rp.h.id = 0x20000000;				/* the id of an XPC reply: libxpc checks it */
	xn = 6;
	if (ndesc) { xw[xn++] = ndesc; }
}

static void
xdict(void)
{
	xw[xn++] = 0x40585043; xw[xn++] = 5; xw[xn++] = 0xf000;
	xsizeat = xn; xw[xn++] = 0;
	xcountat = xn; xw[xn++] = 0;
	xcount = 0;
}

static void
xkey(const char *k)
{
	u32 n = 0;

	while (k[n]) n++;
	n++;						/* the NUL */
	{
		char *d = (char *)&xw[xn];
		u32 i;

		for (i = 0; i < ((n + 3) & ~3u); i++) d[i] = i < n ? k[i] : 0;
	}
	xn += (n + 3) / 4;
	xcount++;
}

static void xu64(const char *k, u64 v) { xkey(k); xw[xn++] = 0x4000; xw[xn++] = (u32)v; xw[xn++] = (u32)(v >> 32); }
static void xi64(const char *k, i64 v) { xkey(k); xw[xn++] = 0x3000; xw[xn++] = (u32)v; xw[xn++] = (u32)((u64)v >> 32); }
static void
xstr(const char *k, const char *v)
{
	u32 n = 0, i;

	while (v[n]) n++;
	n++;
	xkey(k);
	xw[xn++] = 0x9000; xw[xn++] = n;
	for (i = 0; i < ((n + 3) & ~3u); i++) ((char *)&xw[xn])[i] = i < n ? v[i] : 0;
	xn += (n + 3) / 4;
}

static void
xdata(const char *k, const void *v, u32 n)
{
	u32 i;

	xkey(k);
	xw[xn++] = 0x8000; xw[xn++] = n;
	for (i = 0; i < ((n + 3) & ~3u); i++) ((char *)&xw[xn])[i] = i < n ? ((const char *)v)[i] : 0;
	xn += (n + 3) / 4;
}

static void
xbool(const char *k, int v)
{
	xkey(k); xw[xn++] = 0x2000; xw[xn++] = v ? 1 : 0;
}

/* a dictionary inside the answer: xnest_begin, the entries (xstr, xbool, ...), xnest_end; the entries are counted apart from the answer's own */
static u32 nest_sizeat, nest_countat, nest_saved;
static void
xnest_begin(const char *k)
{
	xkey(k);
	nest_saved = xcount;
	xw[xn++] = 0xf000;
	nest_sizeat = xn; xw[xn++] = 0;
	nest_countat = xn; xw[xn++] = 0;
	xcount = 0;
}

static void
xnest_end(void)
{
	xw[nest_sizeat] = (xn - nest_sizeat - 1) * 4;
	xw[nest_countat] = xcount;
	xcount = nest_saved;
}

static void xemptydict(const char *k) { xkey(k); xw[xn++] = 0xf000; xw[xn++] = 4; xw[xn++] = 0; }
static void xport(const char *k, u32 type) { xkey(k); xw[xn++] = type; }
static void xemptyarray(const char *k) { xkey(k); xw[xn++] = 0xe000; xw[xn++] = 4; xw[xn++] = 0; }

static void
xsend(void)
{
	xw[xsizeat] = (xn - xsizeat - 1) * 4;
	xw[xcountat] = xcount;
	rp.h.size = xn * 4;
	mach_msg(&rp.h, MACH_SEND_MSG, xn * 4, 0, 0, MACH_MSG_TIMEOUT_NONE, 0);
}

/* the audit token of the request, in the trailer */
static const u32 *
trailer_of(const struct hdr *h)
{
	return ((const u32 *)((const char *)h + ((h->size + 3) & ~3u)));
}

static void
vouch(const struct hdr *q)
{
	const u32 *tr = trailer_of(q);

	xu64("req_pid", tr[10]);
	xu64("rec_execcnt", tr[12]);
}

/* May the sender of a request look a service name up?  launchd asks the kernel about the sender's sandbox profile, as on a Mac
 * (operation mach-lookup with the global name); a process without a profile may. */
typedef struct { u32 val[8]; } atok_t;
extern int sandbox_check_by_audit_token(atok_t token, const char *operation, int type, ...);
#define	SBX_FILTER_GLOBAL_NAME	2

static int
sandbox_denies_lookup(const struct hdr *q, const char *name)
{
	const u32 *tr = trailer_of(q);
	atok_t t;
	int i;

	for (i = 0; i < 8; i++)
		t.val[i] = tr[5 + i];
	return (sandbox_check_by_audit_token(t, "mach-lookup", SBX_FILTER_GLOBAL_NAME, name) == 1);
}

/* the answer: a dictionary with no entry, or with {"error": code} */
static void
reply(const struct hdr *q, int with_error, int code)
{
	if (q->remote == 0) {
		out("launchd: no reply port for "); outx(q->id); out("\n");
		return;
	}
	xbegin(q, 0);
	xdict();
	if (with_error)
		xi64("error", code);
	vouch(q);
	xsend();
}

/* the answer with a port: {"port": <right>}.  disp: 20 makes a send right from the receive right that this task holds, 19 copies a send right that it holds, 16 moves the receive right to
 * the requester (the check-in of a service; the type word of a receive right in the XPC data is 0x15000, of a send right 0xd000) */
static void
reply_port_key(const struct hdr *q, const char *key, u32 svc, u32 disp)
{
	if (q->remote == 0)
		return;
	xbegin(q, 1);
	xw[xn++] = svc; xw[xn++] = 0; xw[xn++] = (disp << 16) | 0;	/* the descriptor: the right, type 0 = port */
	xdict();
	xport(key, disp == 16 ? 0x15000 : 0xd000);
	vouch(q);
	xsend();
}

static void
reply_port(const struct hdr *q, u32 svc, u32 disp)
{
	reply_port_key(q, "port", svc, disp);
}

/* the services: the ones that this task serves (the dirhelper) and the ones that a program checked in (this task keeps a send right for the look-ups) */
/* the domain (the name of the manager: "System", "Aqua" for a user session) of the jobs that this launchd started, by pid; a program that was not started here is in "System" */
static struct { int pid; char domain[16]; } jobs[32];

static const char *
domain_of(u32 pid)
{
	int i;

	for (i = 0; i < 32; i++)
		if (jobs[i].pid == (int)pid) return (jobs[i].domain);
	return ("System");
}

static void
domain_add(int pid, const char *dm)
{
	int i, q;

	for (i = 0; i < 32 && jobs[i].pid; i++) ;
	if (i == 32) return;
	jobs[i].pid = pid;
	for (q = 0; dm[q] && q < 15; q++) jobs[i].domain[q] = dm[q];
	jobs[i].domain[q] = 0;
}

struct svc { int used, own, pre, claimed, job, hidden, dom; char name[96]; u32 port; int hsp; int kept, reset; };	/* kept: the receive right comes back when the job lets go of it (the port stays, see svc_keep); reset: ResetAtClose, the port dies with the job; hsp: the HostSpecialPort number (0: none); job: index in ljobs + 1 (0: none); hidden: HideUntilCheckIn (not found by a look-up before the check-in) */		/* pre: made at the start (the MachServices of a plist without HideUntilCheckIn: look-ups work before the check-in) */
static struct svc svcs[256];
static void demand_tick(char **envp);
static void hsp_register(struct svc *s, int which);

/*
 * The bootstrap domains of this launchd (what a Mac's launchd calls system, user/<uid>, gui/<uid> = login/<asid> and pid/<pid>): a name lives in one domain and is found from that
 * domain and from the ones below it (pid -> gui -> user -> system), so a daemon of the system is seen by everybody and an agent of a user only by that user's processes.  The
 * domain has its own port (user and gui; a task whose bootstrap port is that port is in the domain: launchctl bsexec / asuser, bootstrap_look_up_per_user), and a request that comes on
 * the system port is put in the domain of its sender (the audit session of the sender: darwinator has one per user, 100000 + uid, so user/<uid> and its gui/<uid>).  Evidence:
 * docs development/LAUNCHD-DOMAINS.md (observed on the Mac: launchctl print system|user/501|gui/501|pid/N, managername Background | Aqua | System, manageruid, managerpid 1,
 * bootstrap_look_up_per_user).  The root launchd of the image is the system domain; any other launchd (started by anybody) has a domain tree of its own, see darwinator.
 */
#define	ND	96
#define	DK_SYSTEM	0
#define	DK_USER		1
#define	DK_GUI		2
#define	DK_PID		3
struct dom { int used, kind, id, parent; u32 port; };	/* id: the uid, or the pid; parent: index of the domain that is searched after this one (-1: none); port: 0 for a pid domain */
static struct dom doms[ND];
static u32 pset;						/* the port set that the domain ports are in */
static u32 pd_port;						/* MACH_NOTIFY_PORT_DESTROYED messages: the receive rights of services whose holder let go */

static int
dom_find(int kind, int id)
{
	int i;

	for (i = 0; i < ND; i++)
		if (doms[i].used && doms[i].kind == kind && doms[i].id == id)
			return (i);
	return (-1);
}

static int
dom_by_port(u32 p)
{
	int i;

	for (i = 0; i < ND; i++)
		if (doms[i].used && doms[i].port == p && p != 0)
			return (i);
	return (-1);
}

/* a domain that exists: made with its port when it is a user or gui domain.  -1 when the table is full. */
static int
dom_get(int kind, int id, int parent)
{
	int i = dom_find(kind, id), k;
	u32 p = 0;

	if (i >= 0)
		return (i);
	for (i = 0; i < ND && doms[i].used; i++) ;
	if (i == ND) {	/* a pid domain whose process is gone is free */
		for (k = 1; k < ND; k++)
			if (doms[k].used && doms[k].kind == DK_PID && kill(doms[k].id, 0) != 0) {
				int q;

				for (q = 0; q < 256; q++) if (svcs[q].used && svcs[q].dom == k) svcs[q].used = 0;
				doms[k].used = 0;
				if (i == ND) i = k;
			}
		if (i == ND) return (-1);
	}
	if (kind == DK_USER || kind == DK_GUI) {
		if (mach_port_allocate(mach_task_self_, 1, &p) != 0 || mach_port_insert_right(mach_task_self_, p, p, 20) != 0 || mach_port_move_member(mach_task_self_, p, pset) != 0)
			return (-1);
	}
	doms[i].used = 1; doms[i].kind = kind; doms[i].id = id; doms[i].parent = parent; doms[i].port = p;
	return (i);
}

/* the domain a name is looked up in for a request: a pid domain of the sender (what it registered in its own domain), then the domain of its port or its user's session */
static int
dom_of_sender(u32 local, u32 uid, u32 pid)
{
	int d = dom_by_port(local), pd;

	if (d < 0) d = 0;
	if (d == 0 && uid != 0) {			/* a request of a user on the system port (a process that was started from the root launchd): the user's own domains first */
		int u = dom_get(DK_USER, (int)uid, 0), g = dom_find(DK_GUI, (int)uid);

		d = g >= 0 ? g : (u >= 0 ? u : 0);
	}
	pd = dom_find(DK_PID, (int)pid);
	if (pd >= 0 && doms[pd].parent == d) return (pd);
	return (d);
}

/* the service of a name as seen from a domain: this one, then its parents */
static struct svc *
svc_find_in(int d, const char *n)
{
	int i, guard = 0;

	while (d >= 0 && guard++ < 8) {
		for (i = 0; i < 256; i++)
			if (svcs[i].used && svcs[i].dom == d && same(n, svcs[i].name)) return (&svcs[i]);
		d = doms[d].parent;
	}
	return (0);
}

static int ldom;						/* the domain that the plists on the command line are loaded into (-s, -u UID, -g UID) */
static const char *statedir = "/var/run/pearos-jobs";	/* the pid files of the jobs (-D): one directory for each launchd, or the jobs of two of them with the same label would take each other's file */

/* statedir/<label>.pid */
static void
pid_path(char *buf, int max, const char *label)
{
	int q, n = 0;

	for (q = 0; statedir[q] && n < max - 8; q++) buf[n++] = statedir[q];
	buf[n++] = '/';
	for (q = 0; label[q] && n < max - 6; q++) buf[n++] = label[q];
	for (q = 0; ".pid"[q]; q++) buf[n++] = ".pid"[q];
	buf[n] = 0;
}

/*
 * Jobs from launchd property lists (the format of /System/Library/LaunchDaemons and LaunchAgents on the Mac): an argument that ends in ".plist" is a job.
 * Read: Label, ProgramArguments (or Program), MachServices (the names exist from the start: a look-up before the check-in works, the messages wait in the port),
 * RunAtLoad (started now; otherwise at the first look-up of one of its names, the on-demand start of the Mac's launchd), UserName (the job runs as that user:
 * started through chroot(8) -u -g / (in the foreground, the same pid); a check-in for one of its names is accepted from that user's processes).
 */
/* 2026-12-19: paths of 160 bytes cut the program path of a deep XPC service (HIServices .../XPCServices/com.apple.hiservices-xpcservice.xpc/Contents/MacOS/... is 203): chroot then ran the .xpc directory (Permission denied) and the access(X_OK) check passed on the cut path. */
#define	CALMAX	32		/* dictionaries of one StartCalendarInterval array */
struct ljob { char label[96]; char args[8][320]; int nargs; char user[32]; int uid, gid, runatload, started, keepalive, pid, throttle; unsigned long started_at, restart_at; char env[8][320]; int nenv; char out[320], err[320]; unsigned int creator[8]; int hascreator; char xskey[8][40], xsval[8][64], xstype[8]; int nxs; int isinst, tmpl; u32 iport; int iclaimed; unsigned char iuuid[16]; int hasuuid; int checkedin, cmdline, xpcsvc; int interval, ncal, agent; u64 ifire; time_t fire; struct cal_when cal[CALMAX]; };	/* checkedin: the running instance has checked in a name; xpcsvc: the plist stands in for an XPC service bundle (XPCService); cmdline: a program of the command line, not a property list */
/* The slots 0 .. JSTATIC-1 are the jobs of the plists (nljobs of them); JSTATIC .. NJOBS-1 are the instances of an XPC service with _MultipleInstances (WebKit's WebContent, Networking, GPU):
 * each look-up of the service by its bundle identifier (0x324) starts a new process with a port of its own (isinst, tmpl = the job it is a copy of, iport = its port). */
#define	JSTATIC	128
#define	NJOBS	192
#define	JLIVE(i)	((i) < nljobs || ((i) >= JSTATIC && ljobs[i].isinst))
static struct ljob ljobs[NJOBS];
static int nljobs;
static char plbuf[16384], pwbuf[16384];		/* the property list being read; /etc/passwd */
static const char *agent_user;			/* set while the plists of a LaunchAgents directory are loaded: the user they run as */
static char agent_name[32], agent_home[128];


static int
pl_find(const char *buf, int from, const char *pat)		/* index just after pat in buf, -1 if not found */
{
	int i, k;

	for (i = from; buf[i]; i++) {
		for (k = 0; pat[k] && buf[i + k] == pat[k]; k++) ;
		if (!pat[k]) return (i + k);
	}
	return (-1);
}

static int
pl_string(const char *buf, int from, char *out, int max)	/* the text of the next <string>...</string> from `from`; index after it, -1 */
{
	int i = pl_find(buf, from, "<string>"), k = 0;

	if (i < 0) return (-1);
	while (buf[i] && buf[i] != '<' && k < max - 1) {
		if (buf[i] == '&') {		/* the five entities of XML */
			static const char *ent[] = { "&amp;", "&lt;", "&gt;", "&quot;", "&apos;" }, rep[] = "&<>\"'";
			int e, l;

			for (e = 0; e < 5; e++) {
				for (l = 0; ent[e][l] && buf[i + l] == ent[e][l]; l++) ;
				if (!ent[e][l]) break;
			}
			if (e < 5) { out[k++] = rep[e]; i += l; continue; }
		}
		out[k++] = buf[i++];
	}
	out[k] = 0;
	return (i);
}

static int
pl_value_of(const char *buf, const char *key)			/* index just after <key>key</key>, -1 */
{
	char pat[80];
	int i = 0, k;

	for (k = 0; "<key>"[k]; k++) pat[i++] = "<key>"[k];
	for (k = 0; key[k] && i < 70; k++) pat[i++] = key[k];
	for (k = 0; "</key>"[k]; k++) pat[i++] = "</key>"[k];
	pat[i] = 0;
	return (pl_find(buf, 0, pat));
}

static int
user_uid(const char *name, int *gidp)					/* the uid (and the primary gid) of a user in /etc/passwd, -1 */
{
	int fd = open("/etc/passwd", 0), n, i = 0;

	if (fd < 0) return (-1);
	n = (int)read(fd, pwbuf, sizeof(pwbuf) - 1);
	close(fd);
	if (n <= 0) return (-1);
	pwbuf[n] = 0;
	while (i < n) {
		int k = 0, f, uid = 0;

		while (name[k] && pwbuf[i + k] == name[k]) k++;
		if (!name[k] && pwbuf[i + k] == ':') {
			for (f = i + k + 1; pwbuf[f] && pwbuf[f] != ':'; f++) ;	/* the password field */
			for (f++; pwbuf[f] >= '0' && pwbuf[f] <= '9'; f++) uid = uid * 10 + (pwbuf[f] - '0');
			if (gidp) { int g = 0; if (pwbuf[f] == ':') for (f++; pwbuf[f] >= '0' && pwbuf[f] <= '9'; f++) g = g * 10 + (pwbuf[f] - '0'); *gidp = g; }	/* the primary group: the next field */
			return (uid);
		}
		while (i < n && pwbuf[i] != '\n') i++;
		i++;
	}
	{	/* no such name, but a number: the id itself, with the group of the same number (UserName 501 of a job; the account need not be in /etc/passwd).
		 * Without this the uid was -1, and the job's check-in of its own name was refused: the daemon got no messages. */
		int uid = 0, k = 0;

		for (; name[k] >= '0' && name[k] <= '9' && k < 9; k++) uid = uid * 10 + (name[k] - '0');
		if (k > 0 && !name[k]) { if (gidp) *gidp = uid; return (uid); }
	}
	return (-1);
}

static struct svc *svc_add(const char *n, u32 port, int own, int dom);
static struct svc *svc_find(const char *n, int dom);

/* the XPCService dictionary of the bundle's Info.plist (JoinExistingSession, RunLoopType ...) as the job plist carries it: booleans and strings; the XPC service asks launchd for it (0x2ce) */
static void
xps_load(struct ljob *j)
{
	int i, e, k;

	if ((i = pl_value_of(plbuf, "XPCService")) < 0 || (i = pl_find(plbuf, i, "<dict>")) < 0) return;
	e = pl_find(plbuf, i, "</dict>");
	while (j->nxs < 8 && (k = pl_find(plbuf, i, "<key>")) >= 0 && (e < 0 || k < e)) {
		int n = 0, t;

		while (plbuf[k] && plbuf[k] != '<' && n < 39) j->xskey[j->nxs][n++] = plbuf[k++];
		j->xskey[j->nxs][n] = 0;
		t = pl_find(plbuf, k, "</key>");
		while (plbuf[t] && plbuf[t] != '<') t++;
		if (plbuf[t + 1] == 't' || plbuf[t + 1] == 'f') { j->xstype[j->nxs] = 'b'; j->xsval[j->nxs][0] = plbuf[t + 1] == 't'; i = t + 1; }
		else if (plbuf[t + 1] == 's') { j->xstype[j->nxs] = 's'; if ((i = pl_string(plbuf, t, j->xsval[j->nxs], 64)) < 0) break; }
		else break;
		j->nxs++;
	}
}

static u64
uptime(void)				/* seconds since the boot, not counting sleep */
{
	static u32 tb[2];

	if (tb[1] == 0)
		mach_timebase_info(tb);
	return (mach_absolute_time() / 1000000000UL * tb[0] / tb[1]);
}

/* the name and the home of a uid in /etc/passwd; the number itself when there is no such account */
static void
user_of(int uid)
{
	int fd = open("/etc/passwd", 0), n = 0, i = 0, k, v = uid;
	char t[16];

	if (fd >= 0) { n = (int)read(fd, pwbuf, sizeof(pwbuf) - 1); close(fd); }
	pwbuf[n > 0 ? n : 0] = 0;
	agent_home[0] = 0;
	while (i < n) {
		int f = i, field = 0, u = 0, e = i;

		while (e < n && pwbuf[e] != '\n') e++;
		for (; f < e && field < 2; f++) if (pwbuf[f] == ':') field++;
		for (; pwbuf[f] >= '0' && pwbuf[f] <= '9'; f++) u = u * 10 + (pwbuf[f] - '0');
		if (field == 2 && u == uid && pwbuf[i] != '#') {
			for (k = 0; k < 31 && pwbuf[i + k] != ':'; k++) agent_name[k] = pwbuf[i + k];
			agent_name[k] = 0;
			/* name:password:uid:gid:class:change:expire:gecos:home:shell or name:password:uid:gid:gecos:home:shell: the home is before the last field */
			{ int last = e, h; while (last > i && pwbuf[last - 1] != ':') last--; h = last - 1; while (h > i && pwbuf[h - 1] != ':') h--;
			  for (k = 0; k < 127 && h + k < last - 1; k++) agent_home[k] = pwbuf[h + k]; agent_home[k] = 0; }
			return;
		}
		i = e + 1;
	}
	k = 0; do { t[k++] = (char)('0' + v % 10); v /= 10; } while (v && k < 15);
	for (i = 0; i < k; i++) agent_name[i] = t[k - 1 - i];
	agent_name[k] = 0;
}

/* <key>name</key><integer>n</integer> pairs of one dictionary of StartCalendarInterval, from `from` (after <dict>) to `end` */
static void
cal_add(struct ljob *j, int from, int end)
{
	struct cal_when w;
	int k;

	cal_init(&w);
	while ((k = pl_find(plbuf, from, "<key>")) >= 0 && k < end) {
		char key[16];
		int n = 0, t, neg = 0;
		long v = 0;

		while (plbuf[k] && plbuf[k] != '<' && n < 15) key[n++] = plbuf[k++];
		key[n] = 0;
		from = k;
		if ((t = pl_find(plbuf, k, "<")) < 0 || pl_find(plbuf + t - 1, 0, "</key>") != 6 || (t = pl_find(plbuf, t + 5, "<")) < 0 || pl_find(plbuf + t - 1, 0, "<integer>") != 9)
			goto bad;		/* the value is not an integer: this key is left out (caltime.h) */
		t += 8;
		if (plbuf[t] == '-') neg = 1, t++;
		for (; plbuf[t] >= '0' && plbuf[t] <= '9' && v < 100000; t++) v = v * 10 + (plbuf[t] - '0');
		from = t;
		if (cal_set(&w, key, neg ? -v : v) == 0)
			continue;
	bad:
		out("launchd: "); out(j->label); out(": StartCalendarInterval: bad key "); out(key); out(" left out\n");
	}
	if (j->ncal < CALMAX)
		j->cal[j->ncal++] = w;
}

/* StartInterval and StartCalendarInterval (a dictionary or an array of dictionaries) */
static void
timer_load(struct ljob *j)
{
	int i, t, v = 0, arr, end, e;

	if ((i = pl_value_of(plbuf, "StartInterval")) >= 0 && (t = pl_find(plbuf, i, "<integer>")) >= 0) {
		for (; plbuf[t] >= '0' && plbuf[t] <= '9' && v < 100000000; t++) v = v * 10 + (plbuf[t] - '0');
		j->interval = v;
	}
	if ((i = pl_value_of(plbuf, "StartCalendarInterval")) < 0 || (t = pl_find(plbuf, i, "<")) < 0)
		return;
	arr = plbuf[t] == 'a';
	end = arr ? pl_find(plbuf, t, "</array>") : -1;
	if (arr && end < 0)
		return;
	if (!arr && pl_find(plbuf + t - 1, 0, "<dict/>") == 7) {	/* no key: every minute */
		cal_add(j, t, t);
		return;
	}
	e = t - 1;
	for (;;) {
		int open = pl_find(plbuf, e, "<dict"), close;

		if (open < 0 || (arr && open > end))
			break;
		if (plbuf[open] == '/') {
			cal_add(j, open, open);
			e = open;
		} else {
			if ((close = pl_find(plbuf, open, "</dict>")) < 0)
				break;
			cal_add(j, open, close);
			e = close;
		}
		if (!arr)
			break;
	}
}

/* the next time of the calendar entries after now, 0 for none */
static time_t
calendar_next(const struct ljob *j, time_t now)
{
	time_t best = 0, t;
	int i;

	for (i = 0; i < j->ncal; i++)
		if ((t = cal_next(&j->cal[i], now)) > now && (best == 0 || t < best))
			best = t;
	return (best);
}

static void
job_load(const char *path)
{
	struct ljob *j;
	int fd, n, i, e;

	if (nljobs >= JSTATIC || (fd = open(path, 0)) < 0) { out("launchd: cannot read the job "); out(path); out("\n"); return; }
	n = (int)read(fd, plbuf, sizeof(plbuf) - 1);
	close(fd);
	if (n <= 0) return;
	plbuf[n] = 0;
	j = &ljobs[nljobs];
	{	/* the slot of an earlier job that was not kept must be clean */
		char *z = (char *)j; unsigned long q;

		for (q = 0; q < sizeof(*j); q++) z[q] = 0;
	}
	if ((i = pl_value_of(plbuf, "Label")) >= 0) pl_string(plbuf, i, j->label, sizeof(j->label));
	if ((i = pl_value_of(plbuf, "ProgramArguments")) >= 0) {
		e = pl_find(plbuf, i, "</array>");
		while (j->nargs < 7 && (i = pl_string(plbuf, i, j->args[j->nargs], sizeof(j->args[0]))) >= 0 && (e < 0 || i < e)) j->nargs++;
	} else if ((i = pl_value_of(plbuf, "Program")) >= 0 && pl_string(plbuf, i, j->args[0], sizeof(j->args[0])) >= 0)
		j->nargs = 1;
	if ((i = pl_value_of(plbuf, "UserName")) >= 0) pl_string(plbuf, i, j->user, sizeof(j->user));
	if (agent_user != 0) {		/* a LaunchAgent runs as the user of the session; its own UserName is ignored, as on the Mac */
		int k;

		for (k = 0; k < 31 && agent_user[k]; k++) j->user[k] = agent_user[k];
		j->user[k] = 0; j->agent = 1;
		for (k = 0; j->label[k]; k++) if (j->label[k] == '/') { out("launchd: a label with a slash\n"); return; }	/* the label names the pid file */
		for (k = 0; k < nljobs; k++) if (same(ljobs[k].label, j->label)) return;
	}
	for (n = 0; loading && n < nljobs; n++)		/* `-l`: loaded already (launchctl bootstrap of a loaded service is refused on the Mac) */
		if (same(ljobs[n].label, j->label)) return;
	j->gid = 0; j->uid = j->user[0] ? user_uid(j->user, &j->gid) : (int)getuid();	/* a job without UserName runs as the user of this launchd (root for the system's) */
	if ((i = pl_value_of(plbuf, "RunAtLoad")) >= 0) { int t = pl_find(plbuf, i, "<"); j->runatload = t >= 0 && plbuf[t] == 't'; }
	if ((i = pl_value_of(plbuf, "KeepAlive")) >= 0) {	/* true; or a dictionary: SuccessfulExit false = again only after an exit that failed (2), true = only after one that succeeded (3); other conditions: always (1) */
		int t = pl_find(plbuf, i, "<");
		j->keepalive = t >= 0 && plbuf[t] == 't' ? 1 : 0;
		if (t >= 0 && plbuf[t] == 'd') {
			int se = pl_value_of(plbuf + i, "SuccessfulExit"), u = se >= 0 ? pl_find(plbuf + i + se, 0, "<") : -1;
			j->keepalive = se < 0 ? 1 : (plbuf[i + se + u] == 'f' ? 2 : 3);
		}
	}
	j->throttle = 10;					/* ThrottleInterval: the Mac's launchd starts a job again at most every 10 seconds unless the job says otherwise */
	if ((i = pl_value_of(plbuf, "ThrottleInterval")) >= 0) { int t = pl_find(plbuf, i, "<integer>"), v = 0; if (t >= 0) { for (; plbuf[t] >= '0' && plbuf[t] <= '9'; t++) v = v * 10 + (plbuf[t] - '0'); j->throttle = v; } }
	if ((i = pl_value_of(plbuf, "StandardOutPath")) >= 0) pl_string(plbuf, i, j->out, sizeof(j->out));
	if ((i = pl_value_of(plbuf, "StandardErrorPath")) >= 0) pl_string(plbuf, i, j->err, sizeof(j->err));
	if ((i = pl_value_of(plbuf, "EnvironmentVariables")) >= 0 && (i = pl_find(plbuf, i, "<dict>")) >= 0) {	/* <key>NAME</key><string>value</string> pairs: NAME=value */
		int e = pl_find(plbuf, i, "</dict>"), k;

		while (j->nenv < 8 && (k = pl_find(plbuf, i, "<key>")) >= 0 && (e < 0 || k < e)) {
			char *d = j->env[j->nenv]; int n = 0;

			while (plbuf[k] && plbuf[k] != '<' && n < 100) d[n++] = plbuf[k++];
			d[n++] = '=';
			if ((i = pl_string(plbuf, k, d + n, (int)sizeof(j->env[0]) - n)) < 0) break;
			j->nenv++;
		}
	}
	xps_load(j);
	if ((i = pl_value_of(plbuf, "Disabled")) >= 0 && (e = pl_find(plbuf, i, "<")) >= 0 && plbuf[e] == 't') return;
	timer_load(j);
	if (j->nargs == 0) { out("launchd: job without a program: "); out(path); out("\n"); return; }
	if (j->args[0][0] == '/' && access(j->args[0], 1 /* X_OK */) != 0) {
		/* the program is not on this system (Apple's own programs come from the cache disk of macdeps, and that disk may lack them): the job is not loaded and its
		 * names are not registered, so a look-up fails at once (BOOTSTRAP_UNKNOWN_SERVICE, as on a system without the service) instead of handing out a port that nobody
		 * will ever read: the Finder waited for ever in a ViewBridge request of this kind (ISO 18) */
		out("launchd: job "); out(j->label); out(" not loaded: no program "); out(j->args[0]); out("\n");
		return;
	}
	if (j->ncal > 0) j->fire = calendar_next(j, (time_t)time(0));
	if (j->interval > 0) j->ifire = uptime() + (u64)j->interval;
	j->xpcsvc = pl_value_of(plbuf, "XPCService") >= 0;
	nljobs++;
	if ((i = pl_value_of(plbuf, "MachServices")) >= 0 && (i = pl_find(plbuf, i, "<dict>")) >= 0) {
		/* the keys at depth 1 are the names; a value may be a dictionary (HideUntilCheckIn, ResetAtClose) */
		int depth = 1;

		while (depth > 0 && plbuf[i]) {
			if (plbuf[i] != '<') { i++; continue; }
			if (pl_find(plbuf + i, 0, "<dict>") == 6) { depth++; i += 6; continue; }
			if (pl_find(plbuf + i, 0, "</dict>") == 7) { depth--; i += 7; continue; }
			if (depth == 1 && pl_find(plbuf + i, 0, "<key>") == 5) {
				char name[96]; int k = 0, hide = 0, hsp = 0, reset = 0; u32 pp = 0; struct svc *ps;

				i += 5;
				while (plbuf[i] && plbuf[i] != '<' && k < 95) name[k++] = plbuf[i++];
				name[k] = 0;
				{	/* the value: a dictionary with HideUntilCheckIn true? (up to the next key at this depth) */
					int v = i, d = 0;

					while (plbuf[v]) {
						if (pl_find(plbuf + v, 0, "<dict>") == 6) d++;
						else if (pl_find(plbuf + v, 0, "</dict>") == 7) { if (d == 0) break; if (--d == 0) break; }
						else if (d == 0 && v > i + 6 && pl_find(plbuf + v, 0, "<key>") == 5) break;
						else if (d == 1 && pl_find(plbuf + v, 0, "<key>HideUntilCheckIn</key>") == 27) { int t = pl_find(plbuf, v + 27, "<"); hide = t >= 0 && plbuf[t] == 't'; }
						else if (d == 1 && pl_find(plbuf + v, 0, "<key>ResetAtClose</key>") == 23) { int t = pl_find(plbuf, v + 23, "<"); reset = t >= 0 && plbuf[t] == 't'; }
						else if (d == 1 && pl_find(plbuf + v, 0, "<key>HostSpecialPort</key>") == 26) {
							int t = pl_find(plbuf, v + 26, "<integer>");

							for (hsp = 0; t >= 0 && plbuf[t] >= '0' && plbuf[t] <= '9'; t++) hsp = hsp * 10 + plbuf[t] - '0';
						}
						v++;
					}
				}
				if ((ps = svc_find(name, ldom)) != 0) { ps->job = nljobs; ps->hidden = hide; ps->reset = reset; hsp_register(ps, j->agent ? 0 : hsp); continue; }	/* a name made at the start (the fixed list): it now belongs to the job */
				if (mach_port_allocate(mach_task_self_, 1, &pp) == 0 && mach_port_insert_right(mach_task_self_, pp, pp, 20) == 0 && (ps = svc_add(name, pp, 0, ldom)) != 0) { ps->pre = 1; ps->job = nljobs; ps->hidden = hide; ps->reset = reset; hsp_register(ps, j->agent ? 0 : hsp); }
				continue;
			}
			i++;
		}
	}
	out("launchd: job "); out(j->label); out(" ("); out(j->args[0]); out(j->interval || j->ncal ? ") timed\n" : ")\n");
}

static void
hsp_register(struct svc *s, int which)
{
	if (which <= 0)
		return;
	s->hsp = which;
	if (host_set_special_port(mach_host_self(), which, s->port) != 0) { out("launchd: cannot set the host special port of "); out(s->name); out("\n"); }
}

/* The receive right of a job's service goes to the job at check-in.  As the Mac's launchd does (MachServices: "the port is recycled, thus leaving clients to remain oblivious
 * to the demand nature of the job"), ask for it back: when the job ends or destroys it, the right returns with the queued messages (MACH_NOTIFY_PORT_DESTROYED), the send
 * rights of the clients stay good, and the next message starts the job again (demand_tick).  Without the kernel's answer (an old darwinator) the port dies as before. */
static void
svc_keep(struct svc *s, u32 pid)
{
	u32 prev = 0;
	int i;

	for (i = 0; !s->job && i < nljobs; i++)		/* a name of the fixed list or of no plist: the program of the command line that checks it in is its job from now on */
		if (ljobs[i].cmdline && ljobs[i].pid == (int)pid) { s->job = i + 1; s->pre = 1; }
	if (s->job)
		ljobs[s->job - 1].checkedin = 1;
	if (s->job && !s->reset && mach_port_request_notification(mach_task_self_, s->port, 69, 0, pd_port, 21 /* MAKE_SEND_ONCE */, &prev) == 0)
		s->kept = 1;
}

/* a receive right came back: the port descriptor follows the header and the descriptor count */
static void
svc_returned(u32 name)
{
	int i;

	for (i = 0; i < 256; i++)
		if (svcs[i].used && svcs[i].kept && svcs[i].port == name) {
			svcs[i].claimed = 0;
			out("launchd: the port of "); out(svcs[i].name); out(" is back\n");
			return;
		}
	mach_port_destroy(mach_task_self_, name);		/* its service is gone (a domain that ended) */
}

/* A job that ended (or could not be spawned) without having checked in: the requests that wait in the ports of its names will never be answered.  The ports are destroyed
 * (the messages go with them: the send-once right of every waiting request dies, so a client that waits for a reply gets an error at once, as it does when the Mac's launchd
 * cannot run a job) and made again, so the next look-up starts the job again.  A job that has checked in a name keeps that name: it is a normal exit. */
static void
job_fail_ports(int idx)
{
	int i, any = 0;

	if (ljobs[idx].checkedin) return;
	for (i = 0; i < 256; i++) if (svcs[i].used && svcs[i].job == idx + 1 && svcs[i].claimed) any = 1;
	if (any) return;
	for (i = 0; i < 256; i++) {
		u32 p = 0;

		if (!svcs[i].used || svcs[i].job != idx + 1 || svcs[i].own || svcs[i].kept) continue;	/* kept: the clients hold send rights, the requests wait for the next instance */
		if (mach_port_destroy(mach_task_self_, svcs[i].port) != 0) continue;
		if (mach_port_allocate(mach_task_self_, 1, &p) == 0 && mach_port_insert_right(mach_task_self_, p, p, 20) == 0) {
			svcs[i].port = p; svcs[i].claimed = 0; ljobs[idx].started = 0;	/* the next look-up starts the job again */
			hsp_register(&svcs[i], svcs[i].hsp);
			out("launchd:   dropped the waiting requests of "); out(svcs[i].name); out("\n");
		}
	}
}

static int
starts(const char *s, const char *p)
{
	while (*p && *s == *p) s++, p++;
	return (!*p);
}

static void
join(char *d, unsigned long max, const char *a, const char *b)
{
	unsigned long n = 0;

	while (*a && n + 1 < max) d[n++] = *a++;
	while (*b && n + 1 < max) d[n++] = *b++;
	d[n] = 0;
}

/* every *.plist of a directory is a job */
static void
dir_load(const char *dir)
{
	void *d = opendir(dir), *e;

	if (d == 0)
		return;
	while ((e = readdir(d)) != 0) {
		const char *name = (const char *)e + 21;	/* struct dirent: d_ino 8, d_seekoff 8, d_reclen 2, d_namlen 2, d_type 1 */
		static char path[1024];
		char sl[1024];
		int n = 0;

		while (name[n]) n++;
		if (name[0] == '.' || n < 7 || !same(name + n - 6, ".plist"))
			continue;
		join(sl, sizeof(sl), dir, "/");
		join(path, sizeof(path), sl, name);
		job_load(path);
	}
	closedir(d);
}

static int
opendir_ok(const char *path)
{
	void *d = opendir(path);

	if (d != 0)
		closedir(d);
	return (d != 0);
}

static void
job_start(int idx, char **envp)
{
	struct ljob *j = &ljobs[idx];
	char *av[24];
	int na = 0, k, pid = 0;

	if (shutting_down)
		return;

	/* One instance per job label, as on the Mac's launchd: a job whose process is running (or was just spawned and has not checked in yet) is never started a second time, whatever asks
	 * (a look-up of one of its names, the KeepAlive restart, RunAtLoad).  The pid is cleared by reap() when the process is gone. */
	if (j->pid > 0) {
		out("launchd: the job "); out(j->label); out(" runs already (pid "); outx((u32)j->pid); out("), not started again\n");
		return;
	}

	static char pidfile[256];
	{	/* statedir/<label>.pid (/var/run/pearos-jobs): the pid of the job's process, for runningboardd (the identity of a job: RBSOSServiceProcessIdentity with its label) */
		mkdir(statedir, 0755);
		pid_path(pidfile, (int)sizeof(pidfile), j->label);
	}
	static char gidstr[16];
	static char openlogs[] = "[ -z \"$1\" ] || exec >>\"$1\"; [ -z \"$2\" ] || exec 2>>\"$2\"; shift 2; exec \"$@\"";
	if (j->user[0] && j->uid != 0) {	/* the job of a user: chroot(8) -u -g / runs it with that user's ids in the foreground and execs it (the same pid: launchd stays its parent and sees it end;
					 * daemon(8) detached at once, launchd took that for the end of the job and started it again every second) */
		int v = j->gid, n = 0; char t[16];
		do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 15);
		for (k = 0; k < n; k++) gidstr[k] = t[n - 1 - k];
		gidstr[n] = 0;
		av[na++] = "/usr/sbin/chroot"; av[na++] = "-u"; av[na++] = j->user; av[na++] = "-g"; av[na++] = gidstr; av[na++] = "-G"; av[na++] = gidstr; av[na++] = "/";	/* -G: only the user's group, none of root's supplementary ones */
	}
	if (j->agent && (j->out[0] || j->err[0])) {	/* a user names the files: they are opened by the job's own user, never by launchd (root) */
		av[na++] = "/bin/sh"; av[na++] = "-c"; av[na++] = openlogs; av[na++] = "sh"; av[na++] = j->out; av[na++] = j->err;
	}
	for (k = 0; k < j->nargs && na < 23; k++) av[na++] = j->args[k];
	av[na] = 0;
	{	/* the environment: launchd's own, XPC_SERVICE_NAME (the job's label, as the Mac's launchd sets it), then EnvironmentVariables */
		static char *ev[96]; static char xsn[128];
		int ne = 0, q, n = 0;

		for (q = 0; envp && envp[q] && ne < 80; q++) ev[ne++] = envp[q];
		for (q = 0; "XPC_SERVICE_NAME="[q]; q++) xsn[n++] = "XPC_SERVICE_NAME="[q];
		for (q = 0; j->label[q] && n < 126; q++) xsn[n++] = j->label[q];
		xsn[n] = 0; ev[ne++] = xsn;
		if (j->agent) {		/* HOME, USER, LOGNAME of the user, in place of launchd's */
			static char ehome[140], euser[48], elog[48];
			int w = 0;

			for (q = 0; q < ne; q++)
				if (!starts(ev[q], "HOME=") && !starts(ev[q], "USER=") && !starts(ev[q], "LOGNAME=")) ev[w++] = ev[q];
			ne = w;
			user_of(j->uid);
			join(ehome, sizeof(ehome), "HOME=", agent_home[0] ? agent_home : "/");
			join(euser, sizeof(euser), "USER=", agent_name);
			join(elog, sizeof(elog), "LOGNAME=", agent_name);
			ev[ne++] = ehome; ev[ne++] = euser; ev[ne++] = elog;
		}
		for (q = 0; q < j->nenv && ne < 95; q++) ev[ne++] = j->env[q];
		ev[ne] = 0;
		{
			void *fa = 0;
			int hasfa = !j->agent && (j->out[0] || j->err[0]) && posix_spawn_file_actions_init(&fa) == 0;

			if (hasfa && j->out[0]) posix_spawn_file_actions_addopen(&fa, 1, j->out, 0x1 | 0x200 | 0x8, 0644);	/* O_WRONLY | O_CREAT | O_APPEND (Darwin values) */
			if (hasfa && j->err[0]) posix_spawn_file_actions_addopen(&fa, 2, j->err, 0x1 | 0x200 | 0x8, 0644);
			j->started = posix_spawn(&pid, av[0], hasfa ? &fa : 0, 0, av, ev) == 0;
			if (hasfa) posix_spawn_file_actions_destroy(&fa);
		}
	}
	j->pid = j->started ? pid : 0;
	j->ifire = j->started || j->interval == 0 ? 0 : uptime() + (u64)j->interval;	/* StartInterval is armed again when the run ends (reap) */
	j->checkedin = 0;
	j->started_at = time(0); j->restart_at = 0;
	if (j->started && j->cmdline)
		domain_add(pid, j->nargs > 1 && same(j->args[j->nargs - 1], "agent") ? "Aqua" : "System");
	if (j->started && !j->isinst) {	/* the spawned process is the job's (chroot execs it) */
		int fd = open(pidfile, 0x1 | 0x200 | 0x400, 0644), n = 0;	/* O_WRONLY | O_CREAT | O_TRUNC */
		char b[16]; unsigned int v = (unsigned int)pid;

		do { b[15 - n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 15);
		if (fd >= 0) { write(fd, b + 16 - n, n); write(fd, "\n", 1); close(fd); }
	}
	out(j->started ? "launchd: started the job " : "launchd: cannot start the job "); out(j->label); out("\n");
	if (!j->started) job_fail_ports(idx);
}


/* A job starts when a message waits in a port that launchd holds (a receive with no room leaves it queued: MACH_RCV_LARGE answers MACH_RCV_TOO_LARGE).  That is how a
 * HostSpecialPort service starts (nobody looks it up: the kernel sends to it) and how a job comes back on demand: the clients of a service whose job ended or was killed
 * still hold send rights to the same port (svc_keep).  Not sooner than ThrottleInterval after the last start.  A HostSpecialPort that died with the job is made again. */
static void
demand_tick(char **envp)
{
	int i;

	for (i = 0; i < 256; i++) {
		struct svc *s = &svcs[i];
		struct ljob *j;
		u32 ty = 0, h[24], p = 0;

		if (!s->used || !(s->hsp || s->kept) || !s->job || (j = &ljobs[s->job - 1])->pid > 0)
			continue;
		if (mach_port_type(mach_task_self_, s->port, &ty) != 0)
			continue;
		if (ty & 0x100000) {		/* dead name */
			if (!s->hsp || mach_port_allocate(mach_task_self_, 1, &p) != 0 || mach_port_insert_right(mach_task_self_, p, p, 20) != 0)
				continue;
			s->port = p; s->claimed = 0; s->kept = 0;
			hsp_register(s, s->hsp);
			continue;
		}
		if (!s->claimed && !(j->started_at && (unsigned long)time(0) < j->started_at + (unsigned long)j->throttle) &&
		    mach_msg(h, MACH_RCV_MSG | MACH_RCV_LARGE | 0x100 /* MACH_RCV_TIMEOUT */, 0, 24, s->port, 0, 0) == 0x10004004) {
			j->started = 0;
			job_start(s->job - 1, envp);
		}
	}
}

/*
 * The timers, every second.  A time that comes while the job runs is missed (launchd.plist(5)); StartInterval counts from the end of the run; after a sleep
 * or a step of the clock a calendar job runs once and the next time is taken from now.  Not sooner than ThrottleInterval after the last start.
 */
static void
timer_tick(char **envp)
{
	time_t now = (time_t)time(0);
	u64 up = uptime();
	int i;

	for (i = 0; i < nljobs; i++) {
		struct ljob *j = &ljobs[i];
		int want = 0;

		if (j->fire != 0 && j->fire <= now) {
			want = j->pid == 0;
			j->fire = calendar_next(j, now);
		}
		if (j->ifire != 0 && j->ifire <= up) {
			want |= j->pid == 0;
			j->ifire = up + (u64)j->interval;
		}
		if (!want)
			continue;
		if (j->started_at && (unsigned long)now < j->started_at + (unsigned long)j->throttle)
			j->restart_at = j->started_at + (unsigned long)j->throttle;	/* reap() starts it then */
		else
			job_start(i, envp);
	}
}

/* does the XPCService dictionary of the job say _MultipleInstances? (WebKit's services: a process for every xpc_connection_create) */
static int
job_multi(const struct ljob *j)
{
	int q;

	for (q = 0; q < j->nxs; q++)
		if (j->xstype[q] == 'b' && j->xsval[q][0] && same(j->xskey[q], "_MultipleInstances")) return (1);
	return (0);
}

/* a new instance of the job idx for the creator (the audit token words of the look-up): a copy of the job with a port of its own; the process is started, the port is for the client
 * (look-up answer) and, at the instance's check-in, for the instance.  The slot index, or -1. */
static int
inst_new(int idx, const u32 *creator, const u32 *uuid, char **envp)
{
	int i, q;
	u32 p = 0;
	struct ljob *n;

	for (i = JSTATIC; i < NJOBS; i++) if (!ljobs[i].isinst) break;
	if (i == NJOBS) { out("launchd: no free slot for an instance of "); out(ljobs[idx].label); out("\n"); return (-1); }
	if (mach_port_allocate(mach_task_self_, 1, &p) != 0 || mach_port_insert_right(mach_task_self_, p, p, 20) != 0) return (-1);
	n = &ljobs[i];
	{ char *a = (char *)n, *b = (char *)&ljobs[idx]; unsigned long z; for (z = 0; z < sizeof(*n); z++) a[z] = b[z]; }
	n->isinst = 1; n->tmpl = idx + 1; n->iport = p; n->iclaimed = 0;
	n->pid = 0; n->started = 0; n->keepalive = 0; n->runatload = 0; n->restart_at = 0;
	for (q = 0; q < 8; q++) n->creator[q] = creator[q];
	n->hascreator = 1;
	n->hasuuid = uuid != 0;
	for (q = 0; q < 16; q++) n->iuuid[q] = uuid ? ((const unsigned char *)uuid)[q] : 0;
	job_start(i, envp);
	if (!n->started) { mach_port_destroy(mach_task_self_, p); n->isinst = 0; n->iport = 0; return (-1); }
	out("launchd:   instance of "); out(n->label); out(" in slot "); outx((u32)i); out(" pid "); outx((u32)n->pid); out("\n");
	return (i);
}

/* a child that ended: the Mach jobs of it */
static void
job_exited(int pid, int st, char **envp)
{
	int i;

		for (i = 0; i < 32; i++) if (jobs[i].pid == pid) jobs[i].pid = 0;
		for (i = 0; i < NJOBS; i++)
			if (JLIVE(i) && ljobs[i].pid == pid) {
				if (ljobs[i].isinst) {		/* an instance of a service with multiple instances: it ends with its connection, its slot and port are free again */
					out("launchd: the instance of "); out(ljobs[i].label); out(" (pid "); outx((u32)pid); out(") exited, status "); outx((u32)st); out("\n");
					if (ljobs[i].iport != 0) mach_port_destroy(mach_task_self_, ljobs[i].iport);
					ljobs[i].isinst = 0; ljobs[i].pid = 0; ljobs[i].iport = 0;
					continue;
				}
				ljobs[i].pid = 0;
				if (ljobs[i].interval > 0) ljobs[i].ifire = uptime() + (u64)ljobs[i].interval;
				ljobs[i].started = 0;		/* gone: the next look-up of one of its names starts it (a look-up that came between the exit and this wait saw the pid and started nothing) */
				out("launchd: the job "); out(ljobs[i].label); out(" exited, status "); outx((u32)st); out("\n");
				if (st != 0) job_fail_ports(i);		/* an exit that failed before the check-in: nobody will answer the requests that wait */
				{	/* its pid file goes (runningboardd must not give the label to a later process with the same pid) */
					char pf[256];

					pid_path(pf, (int)sizeof(pf), ljobs[i].label); unlink(pf);
				}
				{	/* KeepAlive: again, but not sooner than ThrottleInterval after the last start (the Mac: "respawning too quickly ... throttling") */
					int ok = (st & 0x7f) == 0 && ((st >> 8) & 0xff) == 0, again = ljobs[i].keepalive == 1 || (ljobs[i].keepalive == 2 && !ok) || (ljobs[i].keepalive == 3 && ok);
					unsigned long now = time(0);

					if (shutting_down) again = 0;
					if (again && now >= ljobs[i].started_at + (unsigned long)ljobs[i].throttle) job_start(i, envp);
					else if (again) { ljobs[i].restart_at = ljobs[i].started_at + (unsigned long)ljobs[i].throttle; out("launchd:   throttled\n"); }
				}
			}
}

/* the children that ended (launchd is the parent of every job): reaped, so none stays a zombie; a job with KeepAlive starts again at once, another one
 * at the next look-up of one of its names (its port is made again then) */
static void
reap(char **envp)
{
	int st = 0, pid, i;
	unsigned long now0 = time(0);

	for (i = 0; i < nljobs; i++)		/* the throttled ones whose time came */
		if (ljobs[i].restart_at && now0 >= ljobs[i].restart_at && ljobs[i].pid == 0) { ljobs[i].restart_at = 0; job_start(i, envp); }

	while ((pid = wait4(-1, &st, 1 /* WNOHANG */, 0)) > 0) {
		job_exited(pid, st, envp);
		if (getpid() == 1)
			sup_exited(pid, st);
	}
}

static struct svc *
svc_find(const char *n, int dom)		/* in exactly this domain */
{
	int i;

	for (i = 0; i < 256; i++)
		if (svcs[i].used && svcs[i].dom == dom && same(n, svcs[i].name)) return (&svcs[i]);
	return (0);
}

static struct svc *
svc_add(const char *n, u32 port, int own, int dom)
{
	int i, k;

	for (i = 0; i < 256; i++)
		if (!svcs[i].used) {
			char *z = (char *)&svcs[i]; unsigned long q;

			for (q = 0; q < sizeof(svcs[i]); q++) z[q] = 0;		/* a slot of a service that went with its domain must be clean */
			for (k = 0; k < 95 && n[k]; k++) svcs[i].name[k] = n[k];
			svcs[i].name[k] = 0; svcs[i].used = 1; svcs[i].port = port; svcs[i].own = own; svcs[i].dom = dom;
			return (&svcs[i]);
		}
	return (0);
}

/*
 * The service com.apple.bsd.dirhelper: the per-user directories of libsystem_coreservices (confstr(_CS_DARWIN_USER_DIR, _TEMP_DIR, _CACHE_DIR)) live in
 * /var/folders/<2 characters>/<30 characters>/{0,T,C}.  The name is the UUID of the user (16 bytes: the compatibility prefix FFFFEEEE-DDDD-CCCC-BBBB-AAAA and the uid, as
 * membership gives it without a directory service) and the uid again (4 bytes, big endian), 20 bytes in all, written in base 32 with the alphabet below (5 bits at a
 * time, the most significant first).  Found by reading libsystem_coreservices and checked against the names that it asks for (root: zz/zyxvpxvq6csfxvn_n0000000000000).
 * The client asks the service to make the directories when they are missing: the message 0xb86d (no body); the answer is a MIG reply, id 0xb8d1, with the return code.
 */
static const char b32[] = "0123456789_bcdfghjklmnpqrstvwxyz";

static void
user_dir_name(u32 uid, char out[33])
{
	unsigned char b[20] = { 0xff, 0xff, 0xee, 0xee, 0xdd, 0xdd, 0xcc, 0xcc, 0xbb, 0xbb, 0xaa, 0xaa };
	int i, bit;

	for (i = 0; i < 4; i++)
		b[12 + i] = b[16 + i] = (unsigned char)(uid >> (24 - 8 * i));
	for (i = 0; i < 32; i++) {
		u32 v = 0;

		for (bit = 0; bit < 5; bit++) {
			int p = i * 5 + bit;

			v = (v << 1) | ((b[p / 8] >> (7 - p % 8)) & 1);
		}
		out[i] = b32[v];
	}
	out[32] = 0;
}

static void
make_user_dirs(u32 uid, u32 gid)
{
	char n[33], top[24], dir[64], sub[72];
	int i;
	const char *pre = "/var/folders/", *names[] = { "/0", "/T", "/C" };

	user_dir_name(uid, n);
	for (i = 0; pre[i]; i++) top[i] = pre[i];
	top[i++] = n[0]; top[i++] = n[1]; top[i] = 0;
	mkdir("/var/folders", 0755);
	mkdir(top, 0755);
	for (i = 0; top[i]; i++) dir[i] = top[i];
	dir[i++] = '/';
	{
		int k;

		for (k = 2; k < 32; k++) dir[i++] = n[k];
		dir[i] = 0;
	}
	mkdir(dir, 0700);
	chown(dir, uid, gid);
	chmod(dir, 0700);
	for (i = 0; i < 3; i++) {
		int j = 0, k;

		for (k = 0; dir[k]; k++) sub[j++] = dir[k];
		for (k = 0; names[i][k]; k++) sub[j++] = names[i][k];
		sub[j] = 0;
		mkdir(sub, 0700);
		chown(sub, uid, gid);
		chmod(sub, 0700);
	}
}

/* "/var/folders/XX/<30>/" + the subdirectory of which (0: "0", 1: "T", 2: "C") + "/" + the suffix + "/" -> out; the directories are made (mode 0700, owned by the user) when make is set */
static int
suffix_dir(u32 uid, u32 gid, u32 which, const char *suffix, u32 slen, int make, char *out, u32 outsz)
{
	char n[33];
	const char *sub = which == 1 ? "T" : which == 2 ? "C" : "0";
	u32 i, p = 0;

	if (which > 2 || slen == 0 || slen > 200)
		return (22);
	for (i = 0; i < slen; i++) {			/* the suffix is a relative path of plain components */
		char c = suffix[i];

		if (c == 0 && i == slen - 1) break;
		if (c == 0 || c == '\\' || c < 32) return (22);
		if (c == '/' && (i == 0 || suffix[i + 1] == '/')) return (22);
		if (c == '.' && (i == 0 || suffix[i - 1] == '/') && (suffix[i + 1] == '.' || suffix[i + 1] == '/' || suffix[i + 1] == 0)) return (22);
	}
	user_dir_name(uid, n);
	{
		const char *pre = "/var/folders/";

		for (i = 0; pre[i]; i++) out[p++] = pre[i];
	}
	out[p++] = n[0]; out[p++] = n[1]; out[p++] = '/';
	for (i = 2; i < 32; i++) out[p++] = n[i];
	out[p++] = '/'; out[p++] = sub[0]; out[p++] = '/';
	if (make)
		make_user_dirs(uid, gid);
	for (i = 0; i < slen && suffix[i]; i++) {
		if (p + 3 >= outsz) return (63);
		out[p++] = suffix[i];
		if (make && suffix[i + 1] == '/') {
			out[p] = 0; mkdir(out, 0700); chown(out, uid, gid); chmod(out, 0700);
		}
	}
	if (make) { out[p] = 0; mkdir(out, 0700); chown(out, uid, gid); chmod(out, 0700); }
	if (out[p - 1] != '/') out[p++] = '/';
	out[p] = 0;
	return (0);
}

/*
 * The message 0xb870 (dirhelper_create_relative: a fileport of a file of a volume, and which): the directory of the sender on that volume, one level at
 * a time from the volume's mount point.  0: .TemporaryItems/folders.<uid>/TemporaryItems, 1: .Trashes/<uid>, 2: .TemporaryItems/folders.<uid>.
 * The first level is root's, mode 01311; the others are the sender's, mode 0700.  Read from /usr/libexec/dirhelper of macOS 26.7.2.
 */
static int
relative_component(u32 which, int level, u32 uid, char *path, u32 *plen)
{
	char part[24];
	const char *fix = 0;
	u32 n = 0, i;

	if (which > 2)
		return (level == 1 ? -22 : 0);
	if (level == 1)
		fix = which == 1 ? ".Trashes" : ".TemporaryItems";
	else if (level == 3 && which == 0)
		fix = "TemporaryItems";
	else if (level != 2)
		return (0);
	if (fix) {
		while (fix[n]) { part[n] = fix[n]; n++; }
	} else {
		char digits[11];
		int k = 0;
		u32 v = uid;

		if (which != 1)
			for (fix = "folders."; fix[n]; n++) part[n] = fix[n];
		do digits[k++] = (char)('0' + v % 10); while ((v /= 10) != 0);
		while (k) part[n++] = digits[--k];
	}
	if (*plen)
		path[(*plen)++] = '/';
	for (i = 0; i < n; i++) path[(*plen)++] = part[i];
	path[*plen] = 0;
	return (1);
}

static int
create_relative(int fd, u32 which, u32 uid, u32 gid)
{
	static unsigned char sfs[2168];		/* struct statfs: f_mntonname is at 88 */
	char path[96];
	u32 len = 0;
	int top, level, r, err = 0;

	if (fstatfs_inode64(fd, sfs) != 0)
		return (*__error());
	top = open((const char *)sfs + 88, 0x20100000);		/* O_DIRECTORY | O_NOFOLLOW_ANY */
	if (top < 0)
		return (*__error());
	for (level = 1; err == 0 && (r = relative_component(which, level, uid, path, &len)) != 0; level++) {
		unsigned short mode = level == 1 ? 01311 : 0700;
		int d;

		if (r < 0) { err = -r; break; }
		if (mkdirat(top, path, 0700) != 0 && *__error() != 17) { err = *__error(); break; }
		d = openat(top, path, 0x20100000);
		if (d < 0) { err = *__error(); break; }
		if (fchown(d, level == 1 ? 0 : uid, level == 1 ? 0 : gid) != 0)
			err = *__error();
		if (fchmod(d, mode) != 0)
			err = *__error();
		close(d);
	}
	close(top);
	return (err);
}

/* the answer of a MIG routine: the return code only */
static void
mig_reply_code(const struct hdr *q, u32 code)
{
	u32 *w = (u32 *)&rp.h;

	if (q->remote == 0)
		return;
	rp.h.bits = 0x12;
	rp.h.remote = q->remote;
	rp.h.local = 0;
	rp.h.voucher = 0;
	rp.h.id = q->id + 100;
	rp.h.size = 36;
	w[6] = 0; w[7] = 1;				/* NDR record */
	w[8] = code;
	mach_msg(&rp.h, MACH_SEND_MSG, 36, 0, 0, MACH_MSG_TIMEOUT_NONE, 0);
}

static u32 svc_port;
static u32 dir_port;
static int debug_dump = 1;

static u32
tr_uid(const struct hdr *h)
{
	return (trailer_of(h)[6]);
}

/* `launchd -l words...`: asks the launchd of the system to load them, and waits for its answer */
static int
load_client(int argc, char **argv)
{
	static union { struct hdr h; char raw[65536]; } m;
	u32 bp = 0, reply = 0;
	unsigned long n = sizeof(struct hdr);
	int i, k, kr;

	for (i = 2; i < argc; i++) {
		for (k = 0; argv[i][k] && n < sizeof(m) - 8; k++) m.raw[n++] = argv[i][k];
		m.raw[n++] = 0;
	}
	while (n & 3) m.raw[n++] = 0;
	if (task_get_special_port(mach_task_self_, 4, &bp) != 0 || bp == 0 || mach_port_allocate(mach_task_self_, 1, &reply) != 0)
		return (1);
	m.h.bits = 0x13 /* COPY_SEND */ | (21u << 8) /* MAKE_SEND_ONCE */; m.h.size = (u32)n; m.h.remote = bp; m.h.local = reply; m.h.voucher = 0; m.h.id = LOAD_ID;
	kr = mach_msg(&m, MACH_SEND_MSG | MACH_RCV_MSG | 0x100 /* MACH_RCV_TIMEOUT */, (u32)n, sizeof(m), reply, 30000, 0);
	if (kr != 0 || m.h.size < 36 || *(u32 *)(m.raw + 32) != 0) { out("launchd: the launchd of the system did not load them\n"); return (1); }
	return (0);
}

/* is the job the program with these words ("path arg arg")? */
static int
same_words(const struct ljob *j, const char *words)
{
	int a, q;

	for (a = 0; a < j->nargs; a++) {
		for (q = 0; j->args[a][q]; q++, words++) if (*words != j->args[a][q]) return (0);
		if (*words && *words != ' ') return (0);
		while (*words == ' ') words++;
	}
	return (*words == 0);
}

/* the words of the command line, and of a later `launchd -l`: options, directories of property lists, property lists, programs with their arguments.  0, or -1 */
static int
load_args(const char **progs, int n)
{
	int i;

		for (i = 0; i < n && progs[i]; i++) {
			int na = 0, k;
			char buf[256];

			/* options (an argument that starts with a dash): -s the plists that follow are loaded into the system domain (the default), -u UID into user/UID, -g UID into gui/UID;
			 * -D DIR the directory of the pid files of the jobs (default /var/run/pearos-jobs: two launchds must not share it) */
			if (progs[i][0] == '-' && progs[i][1] && !progs[i][2]) {
				int v = 0;

				if (progs[i][1] == 's') { ldom = 0; continue; }
				if ((progs[i][1] == 'u' || progs[i][1] == 'g' || progs[i][1] == 'D') && i + 1 < n && progs[i + 1]) {
					const char *a = progs[++i];

					if (progs[i - 1][1] == 'D') { statedir = a; continue; }
					for (k = 0; a[k] >= '0' && a[k] <= '9'; k++) v = v * 10 + (a[k] - '0');
					k = dom_get(DK_USER, v, 0);
					if (progs[i - 1][1] == 'g' && k >= 0) k = dom_get(DK_GUI, v, k);
					if (k < 0) { out("launchd: no room for a domain\n"); return (-1); }
					ldom = k;
					out("launchd: loading into the domain "); out(progs[i - 1][1] == 'g' ? "gui/" : "user/"); out(a); out("\n");
					continue;
				}
			}

			for (k = 0; progs[i][k] && k < 255; k++) buf[k] = progs[i][k];
			buf[k] = 0;
			if (opendir_ok(buf)) {	/* a directory (/Library/LaunchAgents, ~/Library/LaunchAgents): after -u or -g UID its jobs are that user's agents */
				if (ldom != 0) { user_of(doms[ldom].id); static char au[32]; join(au, sizeof(au), "", agent_name); agent_user = au; }
				dir_load(buf); agent_user = 0; continue;
			}
			if (k > 6 && same(buf + k - 6, ".plist")) { job_load(buf); continue; }	/* a launchd property list: a job */
			{		/* "path arg arg": the words are separated by spaces.  A job like any other, started at load and again after an exit that failed */
				struct ljob *j = &ljobs[nljobs];
				int q, base = 0;

				for (q = 0; loading && q < nljobs; q++)
					if (ljobs[q].cmdline && same_words(&ljobs[q], buf)) break;
				if (loading && q < nljobs) continue;		/* runs already */
				if (nljobs >= JSTATIC) { out("launchd: cannot start "); out(progs[i]); out("\n"); continue; }
				for (k = 0; buf[k] && na < 7; na++) {
					for (q = 0; buf[k] && buf[k] != ' ' && q < (int)sizeof(j->args[0]) - 1; ) j->args[na][q++] = buf[k++];
					j->args[na][q] = 0;
					while (buf[k] == ' ') k++;
				}
				if (na == 0 || access(j->args[0], 1 /* X_OK */) != 0) { out("launchd: cannot start "); out(progs[i]); out("\n"); continue; }
				j->nargs = na;
				for (q = 0; j->args[0][q]; q++) if (j->args[0][q] == '/') base = q + 1;
				for (q = 0; j->args[0][base + q] && q < (int)sizeof(j->label) - 3; q++) j->label[q] = j->args[0][base + q];
				if (na > 1) { j->label[q++] = '.'; j->label[q++] = (char)('0' + nljobs % 10); }	/* lsd-stub runs twice */
				j->label[q] = 0;
				j->uid = (int)getuid(); j->cmdline = 1; j->runatload = 1; j->keepalive = 2; j->throttle = 10;
				nljobs++;
			}
		}
	return (0);
}

static u32 serve_set;			/* the port set that the requests come to */

/* one request, or a second with none: the timers and the children */
static void
serve_once(char **envp)
{
	u32 set = serve_set;
	const u32 *tr;
	int cd;						/* the domain of the request */
	int kr;

	do {	/* "continue" in the body ends the turn */
		kr = mach_msg(&rq.h, MACH_RCV_MSG | MACH_RCV_LARGE | 0x100 /* MACH_RCV_TIMEOUT */ | (3u << 24), 0, sizeof(rq), set, 1000, 0);
		reap(envp);
		demand_tick(envp);
		timer_tick(envp);
		if (kr == 0x10004003 || kr == 0x10004005)	/* MACH_RCV_TIMED_OUT, MACH_RCV_INTERRUPTED: only the reaping */
			continue;
		if (kr == 0x10004004) {				/* MACH_RCV_TOO_LARGE: rq.h.size is the size of the message; take it off the queue, or every receive returns the same error */
			u32 need = rq.h.size;

			kr = mach_msg(&big.h, MACH_RCV_MSG | (need + 68 <= sizeof(big) ? MACH_RCV_LARGE : 0) | 0x100 | (3u << 24), 0, sizeof(big), set, 0, 0);
			out("launchd: dropped a message of "); outx(need); out(" bytes, id "); outx(big.h.id); out(" port "); outx(big.h.local); out(" kr "); outx((u32)kr); out("\n");
			continue;
		}
		if (kr != 0) {
			out("launchd: receive error "); outx((u32)kr); out("\n");
			continue;
		}
		if (rq.h.size > 8192) { out("launchd: large message of "); outx(rq.h.size); out(" bytes, id "); outx(rq.h.id); out("\n"); }
		tr = (const u32 *)(rq.raw + ((rq.h.size + 3) & ~3u));	/* the trailer: type, size, seqno, security token (2 words), audit token (auid euid egid ruid rgid pid ...) */
		if (rq.h.local == pd_port) {
			if (rq.h.id == 69)
				svc_returned(*(const u32 *)(rq.raw + 28));
			continue;
		}
		if (rq.h.local == dir_port) {			/* the dirhelper: the directories of the sender */
			out("launchd: dirhelper request "); outx(rq.h.id); out(" uid "); outx(tr[6]); out("\n");
			if (rq.h.id != 0xb86d) {
				u32 i;

				out("launchd:   size "); outx(rq.h.size); out(":");
				for (i = 0; i < rq.h.size / 4 && i < 40; i++) { out(" "); outx(((u32 *)&rq.h)[i]); }
				out("\n");
			}
			if (rq.h.id == 0xb86d) {
				make_user_dirs(tr[6], tr[7]);
				mig_reply_code(&rq.h, 0);
			} else if (rq.h.id == 0xb86e) {		/* exit when idle: this task stays */
				mig_reply_code(&rq.h, 0);
			} else if (rq.h.id == 0xb870) {
				const u32 *w = (const u32 *)&rq.h;

				/* complex, 52 bytes: one port descriptor (w[7] the fileport, received as a send right), NDR, which */
				if (!(rq.h.bits & 0x80000000u) || rq.h.size != 52 || w[6] != 1 || (w[9] >> 16 & 0xff) != 17) {
					mig_reply_code(&rq.h, (u32)-304);		/* MIG_BAD_ARGUMENTS */
					continue;
				}
				{
					u32 *x = (u32 *)&rp.h;
					u32 euid = tr[6], egid = tr[7];
					int fd, err;

					if (euid == 0) { euid = tr[8]; egid = tr[9]; }		/* root asks for its real user */
					fd = fileport_makefd(w[7]);
					if (fd < 0)
						err = *__error();
					else {
						err = create_relative(fd, w[12], euid, egid);
						close(fd);
					}
					mach_port_deallocate(mach_task_self_, w[7]);
					if (rq.h.remote == 0)
						continue;
					rp.h.bits = 0x12; rp.h.remote = rq.h.remote; rp.h.local = 0; rp.h.voucher = 0; rp.h.id = rq.h.id + 100;
					rp.h.size = 40;
					x[6] = 0; x[7] = 1;		/* NDR record */
					x[8] = 0;			/* RetCode */
					x[9] = (u32)err;
					mach_msg(&rp.h, MACH_SEND_MSG, 40, 0, 0, MACH_MSG_TIMEOUT_NONE, 0);
				}
			} else if (rq.h.id == 0xb872 && rq.h.size >= 48) {		/* (which, flags, suffix: a string, size of the answer): the directory of the process in the user directory, made if need be; the answer has its path */
				const u32 *w = (const u32 *)&rq.h;
				u32 which = w[8], slen = w[11], plen, i;
				static char path[1100];
				int rc = rq.h.size >= 48 + ((slen + 3) & ~3u) - 4 ? suffix_dir(tr[6], tr[7], which, (const char *)&w[12], slen, (w[9] & 0xff) != 0, path, 1024) : 22;

				if (rc != 0) { mig_reply_code(&rq.h, 0x10000000 | rc); continue; }
				for (plen = 0; path[plen]; plen++)
					;
				plen++;
				{
					u32 *x = (u32 *)&rp.h;
					u32 pad = (plen + 3) & ~3u;

					rp.h.bits = 0x12; rp.h.remote = rq.h.remote; rp.h.local = 0; rp.h.voucher = 0; rp.h.id = rq.h.id + 100;
					x[6] = 0; x[7] = 1;
					x[8] = 0;		/* RetCode */
					x[9] = 0;		/* the offset of the string */
					x[10] = plen;		/* its length with the NUL */
					for (i = 0; i < pad; i++) ((char *)&x[11])[i] = i < plen ? path[i] : 0;
					x[11 + pad / 4] = 0;	/* the out int that follows */
					rp.h.size = (11 + pad / 4 + 1) * 4;
					mach_msg(&rp.h, MACH_SEND_MSG, rp.h.size, 0, 0, MACH_MSG_TIMEOUT_NONE, 0);
				}
			} else
				mig_reply_code(&rq.h, 0x47);	/* MIG_BAD_ID-like */
			continue;
		}
		if (rq.h.id == LOAD_ID) {		/* `launchd -l words...`: more services for this launchd, as launchctl bootstrap adds them; the words follow the header, each ended by a NUL */
			static char words[65536];
			static const char *w[300];
			int n = 0, k, len = (int)rq.h.size - (int)sizeof(struct hdr), first = nljobs;

			if (tr[6] != 0 || len <= 0 || len >= (int)sizeof(words)) { mig_reply_code(&rq.h, 1); continue; }
			for (k = 0; k < len; k++) words[k] = rq.raw[sizeof(struct hdr) + k];
			words[len] = 0;
			for (k = 0; k < len && n < 299; ) {
				if (words[k] == 0) { k++; continue; }		/* the padding of the message */
				w[n++] = words + k;
				while (words[k]) k++;
				k++;
			}
			w[n] = 0;
			ldom = 0; loading = 1;
			k = load_args(w, n);
			loading = 0; ldom = 0;
			for (n = first; n < nljobs; n++) if (ljobs[n].runatload) job_start(n, envp);
			mig_reply_code(&rq.h, k == 0 ? 0 : 1);
			continue;
		}
		out("launchd: request "); outx(rq.h.id); out(" from pid "); outx(trailer_of(&rq.h)[10]); out("\n");
		if (xpc_start(&rq.h) == 0) {			/* not an XPC message that is in the message itself (the payload may be out of line): an error answer, so that the sender does not wait for ever */
			out("launchd:   (the body is not in the message: an error answer)\n");
			reply(&rq.h, 1, 3);
			continue;
		}
		if (debug_dump) xpc_dump(&rq.h, xpc_start(&rq.h));
		cd = dom_of_sender(rq.h.local, tr[6], tr[10]);
		if ((rq.h.id & 0xfff) == 0x12d) {		/* vproc_swap_*: a property of the job or of the manager (VPROC_GSK_*) */
			const u32 *g = xpc_find(&rq.h, xpc_start(&rq.h), "outgsk");
			int bd = dom_by_port(rq.h.local);	/* the domain that the answer is about: the one whose port the question came on (the system port: the system, whoever asks) */

			if (bd < 0) bd = 0;

			if (g && (*g >> 12) == 4 && g[1] == 6 && g[2] == 0 /* VPROC_GSK_MGR_NAME */) {
				/* the name of the manager: on the port of a user or gui domain the session type of the domain (a Mac says Background for the user domain of an ssh login, Aqua for the one of the
				 * login window); on the system port what it always said: the domain of the job that this launchd started, System for the rest */
				xbegin(&rq.h, 0); xdict();
				xstr("out", doms[bd].kind == DK_GUI ? "Aqua" : doms[bd].kind == DK_USER ? "Background" : domain_of(trailer_of(&rq.h)[10]));
				vouch(&rq.h); xsend();
			} else if (g && (*g >> 12) == 4 && g[1] == 3 && g[2] == 0 /* VPROC_GSK_MGR_UID: launchctl manageruid (501 in a user domain, 0 in the system one) */) {
				xbegin(&rq.h, 0); xdict(); xi64("out", doms[bd].kind == DK_USER || doms[bd].kind == DK_GUI ? doms[bd].id : 0); vouch(&rq.h); xsend();
			} else if (g && (*g >> 12) == 4 && g[1] == 4 && g[2] == 0 /* VPROC_GSK_MGR_PID: launchctl managerpid (1: every domain is the process 1 of its tree) */) {
				xbegin(&rq.h, 0); xdict(); xi64("out", 1); vouch(&rq.h); xsend();
			} else
				reply(&rq.h, 1, 45);	/* not supported */
			continue;
		}
		if ((rq.h.id & 0xfff) == 0x193) {		/* an XPC event publisher (a job with PublishesEvents: accountsd) asks for the subscriptions of its stream: {"stream"} -> the pairs of token and
								 * descriptor, and whether the first load is complete.  There are no subscribers (LaunchEvents are not read); libxpc aborts on an answer without "events" */
			xbegin(&rq.h, 0); xdict(); xemptyarray("events"); xbool("initial-load-completed", 1); vouch(&rq.h); xsend();
			continue;
		}
		if ((rq.h.id & 0xfff) == 0x196)		/* the publisher waits on the reply port for a change of its subscriptions ({"error": 0} then makes it fetch again): there is none, the right is kept unanswered */
			continue;
		if ((rq.h.id & 0xfff) == 0x2c7) {		/* xpc_copy_bootstrap() of an XPC service (ViewBridge's NSViewServiceApplication calls it: without an answer libxpc traps): {type 5, handle: pid, self: true}
								 * -> {"bootstrap": the service's dictionary, "creator": 32 bytes = the audit token of the process that made launchd start the instance} */
			u32 pid = trailer_of(&rq.h)[10]; int ji;

			for (ji = 0; ji < NJOBS; ji++) if (JLIVE(ji) && ljobs[ji].pid == (int)pid) break;
			if (ji < NJOBS && ljobs[ji].hascreator) {
				out("launchd:   bootstrap of "); out(ljobs[ji].label); out("\n");
				xbegin(&rq.h, 0); xdict(); xemptydict("bootstrap"); xdata("creator", ljobs[ji].creator, 32); vouch(&rq.h); xsend();
			} else
				reply(&rq.h, 1, 3);
			continue;
		}
		if ((rq.h.id & 0xfff) == 0x2ce) {		/* the XPC service's own description ({type 6, self true}): {"identifier": the bundle identifier, "xpcservice-dict": the XPCService dictionary of its Info.plist} */
			u32 pid = trailer_of(&rq.h)[10]; int ji;

			for (ji = 0; ji < NJOBS; ji++) if (JLIVE(ji) && ljobs[ji].pid == (int)pid) break;
			if (ji < NJOBS && ljobs[ji].nxs > 0) {
				int q;

				out("launchd:   xpcservice-dict of "); out(ljobs[ji].label); out("\n");
				xbegin(&rq.h, 0); xdict(); xstr("identifier", ljobs[ji].label);
				xnest_begin("xpcservice-dict");
				for (q = 0; q < ljobs[ji].nxs; q++) { if (ljobs[ji].xstype[q] == 'b') xbool(ljobs[ji].xskey[q], ljobs[ji].xsval[q][0]); else xstr(ljobs[ji].xskey[q], ljobs[ji].xsval[q]); }
				xnest_end();
				vouch(&rq.h); xsend();
			} else
				reply(&rq.h, 1, 3);
			continue;
		}
		if ((rq.h.id & 0xfff) == 0x2c8) {		/* xpc_connection attrs of a process (BoardServices asks for the peer of a connection): an empty set of attributes */
			xbegin(&rq.h, 0); xdict(); xemptydict("attrs"); xsend();
			continue;
		}
		if ((rq.h.id & 0xfff) == 0x338) {		/* _vprocmgr_switch_to_session (nohup, shutdown: _vprocmgr_detach_from_console): {type 7, domain-port, handle 0, session}.  On a Mac (26.7.2,
								 * from an ssh login, from root and from Aqua) the call succeeds and neither the caller's bootstrap port nor its manager name changes; the sessions that differ
								 * are not kept per process here, so there is nothing to move */
			const u32 *s = xpc_find(&rq.h, xpc_start(&rq.h), "session");
			static const char bg[] = "Background";
			int i = 0;

			if (s != 0 && (*s >> 12) == 9)
				while (bg[i] != 0 && ((const char *)(s + 2))[i] == bg[i]) i++;
			if (bg[i] == 0 && s != 0 && ((const char *)(s + 2))[i] == 0) {
				xbegin(&rq.h, 0); xdict(); vouch(&rq.h); xsend();
			} else
				reply(&rq.h, 1, 45);	/* another session: not supported */
			continue;
		}
		if ((rq.h.id & 0xfff) == 0xd3) {		/* bootstrap_get_root: the port of the root domain of this launchd */
			reply_port_key(&rq.h, "rootport", doms[0].port, 20);
			continue;
		}
		if ((rq.h.id & 0xfff) == 0xd1) {		/* bootstrap_look_up_per_user with no name (Apple's libxpc: {type 1, handle 0, uid}): the port of the domain user/<uid>; the same rules as with a name */
			const u32 *ud_ = xpc_find(&rq.h, xpc_start(&rq.h), "uid");
			int ud;

			if (ud_ == 0 || (*ud_ >> 12) != 4) { reply(&rq.h, 1, 22); continue; }
			if (tr_uid(&rq.h) != 0 && tr_uid(&rq.h) != ud_[1]) { out("launchd:   per-user look-up of uid "); outx(ud_[1]); out(" refused\n"); reply(&rq.h, 1, 144); continue; }
			ud = dom_get(DK_USER, (int)ud_[1], 0);
			if (ud < 0) { reply(&rq.h, 1, 3); continue; }
			out("launchd:   the domain port of user/"); outx(ud_[1]); out("\n");
			reply_port(&rq.h, doms[ud].port, 20);
			continue;
		}
		if ((rq.h.id & 0xfff) == 0xcf) {		/* bootstrap_look_up_per_user (type 2, handle = the uid, with a name): the name looked up from user/<uid>; for another user than the
							 * sender's own only root may ask (the Mac answers a user that asks for uid 0 with the error 144) */
			const u32 *ty = xpc_find(&rq.h, xpc_start(&rq.h), "type"), *hd = xpc_find(&rq.h, xpc_start(&rq.h), "handle"), *nm = xpc_find(&rq.h, xpc_start(&rq.h), "name");

			if (ty && (*ty >> 12) == 4 && ty[1] == 2 && hd && (*hd >> 12) == 4) {
				u32 uid = hd[1];
				int ud;

				if (tr_uid(&rq.h) != 0 && tr_uid(&rq.h) != uid) { out("launchd:   per-user look-up of uid "); outx(uid); out(" refused\n"); reply(&rq.h, 1, 144); continue; }
				ud = dom_get(DK_USER, (int)uid, 0);
				if (ud < 0) { reply(&rq.h, 1, 3); continue; }
				if (nm == 0 || (*nm >> 12) != 9) {
					out("launchd:   the domain port of user/"); outx(uid); out("\n");
					reply_port(&rq.h, doms[ud].port, 20);
					continue;
				}
				cd = ud;			/* a name: found from the user's domain by the ordinary look-up below */
			}
		}
		{
			const u32 *v = xpc_find(&rq.h, xpc_start(&rq.h), "name");

			if (v != 0 && (*v >> 12) == 9) {
				out("launchd:   name "); out((const char *)(v + 2)); out("\n");
				{
					u32 rt = rq.h.id & 0xfff;
					struct svc *sv = svc_find_in(cd, (const char *)(v + 2));

					/* not an XPC service: on a Mac it is found in the program's XPC domain (bundles of the app and of its
					 * frameworks), with no look-up of a global name that the profile would have to allow */
					if ((rt == 0xcf || rt == 0x324) && !(sv && sv->job && ljobs[sv->job - 1].xpcsvc) && sandbox_denies_lookup(&rq.h, (const char *)(v + 2))) {
						reply(&rq.h, 1, rt == 0xcf ? 1100 /* BOOTSTRAP_NOT_PRIVILEGED */ : 1);
						continue;
					}

					if (rt == 0xce || rt == 0x325) {	/* the check-in of an instance of a service with multiple instances: the receive right of the instance's own port */
						u32 rpid = trailer_of(&rq.h)[10];
						int ii;

						for (ii = JSTATIC; ii < NJOBS; ii++)
							if (ljobs[ii].isinst && ljobs[ii].pid == (int)rpid && !ljobs[ii].iclaimed) break;
						if (ii < NJOBS) {
							ljobs[ii].iclaimed = 1;
							out("launchd:   check-in of the instance of "); out(ljobs[ii].label); out("\n");
							reply_port(&rq.h, ljobs[ii].iport, 16);
							continue;
						}
					}
					if (rt == 0x32c) {	/* xpc_connection_kill: "<bundle identifier>.<UUID of the instance>" with a signal: the instance of that UUID gets it */
						const char *nm = (const char *)(v + 2);
						const u32 *sg = xpc_find(&rq.h, xpc_start(&rq.h), "signal");
						int ii, n = 0, ok = 0;

						while (nm[n]) n++;
						for (ii = JSTATIC; ii < NJOBS && n > 37 && sg; ii++) {
							static const char hx[] = "0123456789ABCDEF";
							int q, m = 1, ll = 0;

							while (ljobs[ii].label[ll]) ll++;
							if (!ljobs[ii].isinst || !ljobs[ii].hasuuid || ljobs[ii].pid <= 0 || n != ll + 37 || nm[ll] != '.') continue;
							for (q = 0; q < ll; q++) if (nm[q] != ljobs[ii].label[q]) m = 0;
							for (q = 0; q < 16 && m; q++) {
								const char *c = nm + ll + 1 + 2 * q + (q >= 4) + (q >= 6) + (q >= 8) + (q >= 10);

								if (c[0] != hx[ljobs[ii].iuuid[q] >> 4] || c[1] != hx[ljobs[ii].iuuid[q] & 15]) m = 0;
							}
							if (m) { out("launchd:   kill of the instance of "); out(ljobs[ii].label); out(" (pid "); outx((u32)ljobs[ii].pid); out(") with signal "); outx(sg[1]); out("\n"); ok = kill(ljobs[ii].pid, (int)sg[1]) == 0; break; }
						}
						reply(&rq.h, !ok, 3);
						continue;
					}
					if (rt == 0x324 && sv != 0 && sv->job != 0 && job_multi(&ljobs[sv->job - 1])) {	/* the look-up of a service with _MultipleInstances by its bundle identifier: a new instance for every one */
						const u32 *iu = xpc_find(&rq.h, xpc_start(&rq.h), "instance");	/* the UUID of the instance that libxpc made up for the connection */
						int ii = inst_new(sv->job - 1, trailer_of(&rq.h) + 5, (iu && (*iu >> 12) == 0xa) ? iu + 1 : 0, envp);

						if (ii >= 0) { reply_port(&rq.h, ljobs[ii].iport, 19); continue; }
						reply(&rq.h, 1, 3);
						continue;
					}

					if ((rt == 0xce || rt == 0x325) && sv != 0 && sv->pre && !sv->claimed && (sv->job == 0 || tr_uid(&rq.h) == 0 || (int)tr_uid(&rq.h) == ljobs[sv->job - 1].uid)) {	/* a job's name: its user only */	/* the check-in of a service that was made at the start: the receive right goes to it */
						sv->claimed = 1;
						svc_keep(sv, trailer_of(&rq.h)[10]);
						reply_port(&rq.h, sv->port, 16);
						continue;
					}
					if (rt == 0xce || rt == 0x325) {		/* check-in (bootstrap_check_in: 0xce; the listener of an XPC connection: 0x325): the service gets the receive right of its port */
						u32 ty = 0;

						/* the program that held the receive right exited: our send right is a dead name.  launchd of the Mac gets the right back (port-destroyed
						 * notification) and hands it to the next instance of the job; here the next instance gets a new port, and clients that held the old one look it up again */
						if (sv != 0 && (tr_uid(&rq.h) == 0 || (sv->job && (int)tr_uid(&rq.h) == ljobs[sv->job - 1].uid)) && mach_port_type(mach_task_self_, sv->port, &ty) == 0 && (ty & 0x100000)) {
							u32 p = 0;

							if (mach_port_allocate(mach_task_self_, 1, &p) == 0 && mach_port_insert_right(mach_task_self_, p, p, 20) == 0) {
								out("launchd:   check-in again (the previous instance exited)\n");
								sv->port = p; sv->claimed = 1;
								hsp_register(sv, sv->hsp);
								svc_keep(sv, trailer_of(&rq.h)[10]);
								reply_port(&rq.h, sv->port, 16);
								continue;
							}
						}
						if (sv == 0 && tr_uid(&rq.h) == 0) {
							u32 p = 0;

							if (mach_port_allocate(mach_task_self_, 1, &p) == 0 && mach_port_insert_right(mach_task_self_, p, p, 20) == 0)
								sv = svc_add((const char *)(v + 2), p, 0, cd);
							if (sv) { reply_port(&rq.h, sv->port, 16); continue; }
						}
						reply(&rq.h, 1, 1);		/* known already, or not allowed: BOOTSTRAP_NOT_PRIVILEGED-like */
						continue;
					}
					if ((rt >= 0x320 || rt == 0xcf) && sv && sv->hidden && !sv->claimed && !sv->kept) sv = 0;	/* HideUntilCheckIn: not there yet */
					if ((rt >= 0x320 || rt == 0xcf) && sv && sv->job) {	/* a job's name: start the job on demand; a job that exited gets a new port (the messages wait in it until the check-in) */
						u32 ty = 0, p = 0;

						if (sv->claimed && mach_port_type(mach_task_self_, sv->port, &ty) == 0 && (ty & 0x100000) &&
						    mach_port_allocate(mach_task_self_, 1, &p) == 0 && mach_port_insert_right(mach_task_self_, p, p, 20) == 0) {
							sv->port = p; sv->claimed = 0;
							if (ljobs[sv->job - 1].pid == 0) ljobs[sv->job - 1].started = 0;	/* the instance that held the port ended: the next one starts below */
							else {	/* the job's process runs (the KeepAlive instance that has not checked in yet, or one that dropped the right): launchd of the Mac gets the right back (port-destroyed
								 * notification) and the look-up waits for the check-in of the same instance, it never starts a second one (two Docks).  A hidden name is not there until then. */
								out("launchd:   the port of "); out(sv->name); out(" is dead, the job runs (pid "); outx((u32)ljobs[sv->job - 1].pid); out("): no second instance\n");
								if (sv->hidden) sv = 0;
							}
						}
						if (sv != 0 && !ljobs[sv->job - 1].started) {
							if (rt == 0x324) {	/* the look-up of an XPC service by its bundle identifier (type 5): the requester is the creator of the instance */
								const u32 *t = trailer_of(&rq.h); int q;

								for (q = 0; q < 8; q++) ljobs[sv->job - 1].creator[q] = t[5 + q];
								ljobs[sv->job - 1].hascreator = 1;
							}
							job_start(sv->job - 1, envp);
						}
						if (sv != 0 && !ljobs[sv->job - 1].started) sv = 0;	/* the program could not be spawned: not found (the waiting requests were dropped), no port that nobody reads */
					}
					if (rt == 0xcc) {		/* register (bootstrap_register2): a name for a send right that the process gives.  It lives in the pid domain of the process (pid/<pid>: what HIServices registers as
								 * com.apple.axserver in "the domain of the process", flags 1, found by that process's look-ups only) and the send right stays here: HIServices drops its own, and without the right
								 * the port has no sender, the no-more-senders notification comes back at once and the run loop of the app re-arms it for ever (the real Dock spun at 100% CPU) */
						const u32 *w = (const u32 *)&rq.h;
						u32 pid = trailer_of(&rq.h)[10], port = (rq.h.bits & 0x80000000u) && w[6] >= 1 ? w[7] : 0;
						int pd = port != 0 ? dom_get(DK_PID, (int)pid, doms[cd].kind == DK_PID ? doms[cd].parent : cd) : -1;

						if (pd >= 0) {
							struct svc *rs = svc_find((const char *)(v + 2), pd);

							if (rs == 0) rs = svc_add((const char *)(v + 2), port, 0, pd);
							if (rs != 0) {
								rs->port = port;
								out("launchd:   registered for pid "); outx(pid); out(" in pid/"); outx(pid); out("\n");
								reply(&rq.h, 0, 0);
								continue;
							}
						}
						reply(&rq.h, 1, 3);
						continue;
					}
					if ((rt >= 0x320 || rt == 0xcf) && sv) {	/* look-up */
						reply_port(&rq.h, sv->port, sv->own ? 20 : 19);
						continue;
					}
					if (rt >= 0x320 || rt == 0xcf) { out("launchd:   NOT FOUND: "); out((const char *)(v + 2)); out("\n"); }
				}
			}
		}
		out("launchd: no handler for "); outx(rq.h.id); out(", error answer\n");
		reply(&rq.h, (rq.h.id & 0xfff) >= 0x320 || (rq.h.id & 0xfff) == 0xcf, (rq.h.id & 0xfff) == 0xcf ? 1102 : 3);	/* a look-up of a name that does not exist is BOOTSTRAP_UNKNOWN_SERVICE (1102): Apple's libxpc hands the "error" of the answer to bootstrap_look_up unchanged (measured with 2, 3, 78, 113, 1102), a success with no port before */
	} while (0);
}

/* what pid1.c calls (sup.h) */
void
launchd_serve(void)
{
	serve_once(*_NSGetEnviron());
}

void
launchd_daemon(const char *path)
{
	int first = nljobs;

	job_load(path);
	for (; first < nljobs; first++)
		if (ljobs[first].runatload)
			job_start(first, *_NSGetEnviron());
}

void
launchd_stopping(int stopping)
{
	shutting_down = stopping;
}

void
launchd_exited(int pid, int status)
{
	job_exited(pid, status, *_NSGetEnviron());
	sup_exited(pid, status);
}

int
main(int argc, char **argv, char **envp)
{
	u32 port = 0, set = 0;
	int kr;

	if (argc > 1 && argv[1][0] == '-' && argv[1][1] == 'l' && !argv[1][2])
		return (load_client(argc, argv));
	if (getpid() == 1)
		sup_init(argc, argv);
	if ((kr = mach_port_allocate(mach_task_self_, 1, &port)) != 0 ||
	    (kr = mach_port_insert_right(mach_task_self_, port, port, 20)) != 0 ||
	    (kr = mach_port_allocate(mach_task_self_, 1, &dir_port)) != 0 ||
	    (kr = mach_port_allocate(mach_task_self_, 3, &set)) != 0 ||
	    (kr = mach_port_move_member(mach_task_self_, port, set)) != 0 ||
	    (kr = mach_port_move_member(mach_task_self_, dir_port, set)) != 0 ||
	    (kr = mach_port_allocate(mach_task_self_, 1, &pd_port)) != 0 ||
	    (kr = mach_port_move_member(mach_task_self_, pd_port, set)) != 0 ||
	    (kr = task_set_special_port(mach_task_self_, 4, port)) != 0) {
		out("launchd: no bootstrap port, error "); outx((u32)kr); out("\n");
		return (1);
	}
	pset = set;
	serve_set = set;
	{	/* is this the launchd of the system?  darwinator says which task owns the system's bootstrap port (the first launchd of uid 0); another launchd serves a private tree of domains and keeps its
		 * own state, so that it never touches the files of the system's one (the pid files of the jobs) */
		int sp = 0; unsigned long l = sizeof(sp);

		if (sysctlbyname("kern.darwinator.bootstrap_system_pid", &sp, &l, 0, 0) == 0 && sp != 0 && sp != getpid()) {
			static char sd[48]; int n = 0, q; u32 v = (u32)getpid(), dv = 1;

			for (q = 0; "/tmp/launchd."[q]; q++) sd[n++] = "/tmp/launchd."[q];
			while (v / dv >= 10) dv *= 10;
			for (; dv; dv /= 10) sd[n++] = (char)('0' + (v / dv) % 10);
			sd[n] = 0; statedir = sd;
			out("launchd: a private bootstrap domain tree (the system's launchd is pid "); outx((u32)sp); out(")\n");
		}
	}
	doms[0].used = 1; doms[0].kind = DK_SYSTEM; doms[0].id = 0; doms[0].parent = -1; doms[0].port = port;	/* the root domain: the port that this task serves as the bootstrap port of its tree */
	svc_add("com.apple.bsd.dirhelper", dir_port, 1, 0);
	{							/* the MachServices that the plist of the window server has without HideUntilCheckIn: they exist (and can be looked up) before the window server checks in */
		static const char *pre[] = { "com.apple.iohideventsystem", "com.apple.windowserver", "com.apple.PowerManagement.control", "com.apple.lsd.mapdb", "com.apple.lsd.modifydb", "com.apple.coreservices.launchservicesd", 0 };
		int pi;

		for (pi = 0; pre[pi]; pi++) {
			u32 pp = 0;

			if (mach_port_allocate(mach_task_self_, 1, &pp) == 0 && mach_port_insert_right(mach_task_self_, pp, pp, 20) == 0) {
				struct svc *ps = svc_add(pre[pi], pp, 0, 0);

				if (ps) { ps->pre = 1; ps->reset = same(pre[pi], "com.apple.iohideventsystem"); }	/* ResetAtClose on a Mac: clients learn of a restart by the port's death */
			}
		}
	}
	out("launchd: serving the bootstrap port\n");
	if (getpid() != 1) {
		/* the services of the system that are started with the launchd (on a Mac the plists of /System/Library/LaunchDaemons say which): the programs on the command line, or notifyd */
		static const char *dflt[] = { "/usr/sbin/notifyd", 0 };
		const char **progs = dflt;
		int i, n = argc > 1 ? argc - 1 : 1;
		static const char *given[300];

		if (argc > 1) {
			for (i = 0; i < argc - 1 && i < 299; i++) given[i] = argv[i + 1];
			given[i] = 0; progs = given;
		}
		if (load_args(progs, n) != 0) return (1);
	}
	{
		int ji;

		for (ji = 0; ji < nljobs; ji++) if (ljobs[ji].runatload) job_start(ji, envp);
	}
	if (getpid() == 1) {
		sup_boot();
		{		/* the log of the services, on the /var that the boot tasks made */
			static const char *dflt[] = { "/usr/sbin/notifyd" };
			int fd = open("/var/log/launchd.log", 0x1 | 0x200 | 0x8, 0644);

			if (fd >= 0) { dup2(fd, 1); dup2(fd, 2); if (fd > 2) close(fd); }
			out("launchd: process 1, serving the bootstrap port\n");
			if (access(dflt[0], 1) == 0) {
				int first = nljobs;

				loading = 1; load_args(dflt, 1); loading = 0;
				for (; first < nljobs; first++) job_start(first, *_NSGetEnviron());
			}
		}
		for (;;) {
			serve_once(*_NSGetEnviron());
			sup_tick();
		}
	}
	for (;;)
		serve_once(envp);
}
