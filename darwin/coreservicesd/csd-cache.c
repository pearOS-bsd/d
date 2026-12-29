/* csd-cache [SERVICE [FILE [comp]]]: (SERVICE "" = our own thread; FILE gets the raw table) a client of the cacheable routines and of ServerStatus, sent as CarbonCore sends them.  Without SERVICE our coreservicesd runs in a thread
 * of the same process (no launchd, no service name); with "com.apple.CoreServices.coreservicesd" it asks the running daemon.  The CarbonLazyValues table of
 * CLVCacheable (factory 3) is printed decoded, with its size and a sum of its bytes: diff the two outputs on the same machine.  Plain C, no Apple header. */
typedef unsigned int u32;
typedef unsigned long u64;
typedef unsigned char u8;
extern u32 bootstrap_port;
extern int bootstrap_look_up(u32 bp, const char *name, u32 *port);
extern int mach_msg(void *msg, int opt, u32 ssz, u32 rsz, u32 rname, u32 to, u32 notify);
extern long write(int fd, const void *buf, unsigned long n);
extern int open(const char *path, int flags, ...);
extern int mach_port_allocate(u32 task, u32 right, u32 *name);
extern int mach_port_insert_right(u32 task, u32 name, u32 port, u32 disposition);
extern u32 mach_task_self_;
extern int pthread_create(void *t, const void *attr, void *(*fn)(void *), void *arg);
extern int csd_serve(u32 port);
static void out(const char *s) { unsigned long n = 0; while (s[n]) n++; write(1, s, n); }
static void num(u64 v) { char b[24]; int i = 23; b[i] = 0; do b[--i] = (char)('0' + v % 10); while (v /= 10); out(b + i); }
static void snum(long v) { if (v < 0) { out("-"); v = -v; } num((u64)v); }

static u32 rp;
static const char *dumpfile;
static u32 m[1024];

static int rpc(u32 dest, u32 size, u32 id, u32 bits)
{
	m[0] = bits; m[1] = size; m[2] = dest; m[3] = rp; m[4] = 0; m[5] = id;
	return (mach_msg(m, 1 | 2 | 0x100, size, sizeof m, rp, 30000, 0));
}
static void clear(void) { u32 i; for (i = 0; i < 1024; i++) m[i] = 0; }
static void *serve(void *arg) { csd_serve((u32)(u64)arg); return (0); }
static u32 be(const u8 *p) { return ((u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]); }

/* a reply with one out-of-line buffer: address at 0x1c, its count at 0x34, the status or flag at 0x38 */
static void table(const u8 *t, u64 len)
{
	u32 keys, pool, k, i;
	u64 sum = 0, j;

	for (j = 0; j < len; j++) sum = sum * 131 + t[j];
	if (dumpfile) write(open(dumpfile, 0x601 /* write, create, truncate */, 0644), t, len);
	out("size "); num(len); out(" sum "); num(sum); out("\n");
	if (len < 8) return;
	keys = be(t);
	pool = be(t + 4 + keys * 12);
	out("keys "); num(keys); out("\n");
	for (k = 0; k < keys; k++) {
		u32 name = be(t + 4 + k * 12), off = be(t + 8 + k * 12), n = be(t + 12 + k * 12);

		out((const char *)t + pool + name); out(" ("); num(n); out(")\n");
		for (i = 0; i < n; i++) {
			const u8 *v = t + off + i * 16;

			out("  "); out((const char *)t + pool + be(v + 4)); out(" = ");
			if (be(v + 8) == 0) { out("\""); out((const char *)t + pool + be(v + 12)); out("\""); } else num(be(v + 12));
			out("  from "); out((const char *)t + pool + be(v)); out("\n");
		}
	}
}

/* ComponentMgr (factory 0): GetDataWithDomains(command = x86_64 index 3 << 28 | what): 0 component records, 1 file references (both as system, local and
 * user arrays), 2 (Get) the user's directory dates.  An array is {u32 seed, u32 count, u32 room, u32 entry size, entries} big-endian. */
static void array(u32 what, u32 k, const u8 *t, u32 n)
{
	u64 sum = 0; u32 j, len;

	out("  array "); num(k);
	if (n < 16) { out(" none\n"); return; }
	len = 16 + be(t + 4) * be(t + 12);	/* the used part; the rest is room */
	for (j = 4; j < len && j < n; j++) sum = sum * 131 + t[j];
	out(" count "); num(be(t + 4)); out(" entry "); num(be(t + 12)); out(" bytes "); num(n); out(" sum "); num(sum); out("\n");
	if (dumpfile) { char p[256]; u32 q = 0; while (dumpfile[q]) { p[q] = dumpfile[q]; q++; } p[q++] = '.'; p[q++] = (char)('0' + what); p[q++] = (char)('0' + k); p[q] = 0; write(open(p, 0x601, 0644), t, n); }
}
static void components(u32 sess)
{
	u32 handle, what, i, k;

	clear(); m[9] = 0; for (i = 0; "ComponentMgr"[i]; i++) ((char *)(m + 10))[i] = "ComponentMgr"[i];
	rpc(sess, 0x128, 10011, 0x1513);
	handle = m[9];
	out("10011 ComponentMgr ret "); snum((int)m[8]); out(" handle "); out(handle ? "set" : "0"); out("\n");
	for (what = 0; what <= 1; what++) {
		static u64 a[3]; static u32 n[3];

		clear(); m[8] = 1; m[9] = handle; m[10] = 0x30000000 | what;
		rpc(sess, 0x2c, 10015, 0x1513);
		out("10015 command "); num(what); out(" id "); num(m[5]); out(" size "); num(m[1]); out(" status "); snum((int)m[24]); out("\n");
		if (m[1] != 0x64) continue;
		for (k = 0; k < 3; k++) { a[k] = *(u64 *)(m + 7 + 4 * k); n[k] = m[21 + k]; }
		for (k = 0; k < 3; k++) array(what, k, (const u8 *)a[k], n[k]);
	}
	clear(); m[8] = 1; m[9] = handle; m[10] = 0x30000002;
	rpc(sess, 0x2c, 10013, 0x1513);
	out("10013 command 2 id "); num(m[5]); out(" status "); snum((int)m[14]); out("\n");
	if ((m[0] & 0x80000000) && m[1] >= 0x3c) array(2, 0, (const u8 *)*(u64 *)(m + 7), m[13]);
}

int main(int argc, char **argv)
{
	u32 svc = 0, sess, handle, i;
	int kr;

	mach_port_allocate(mach_task_self_, 1, &rp);
	if (argc > 2) dumpfile = argv[2];
	if (argc > 1 && argv[1][0]) {
		if (bootstrap_look_up(bootstrap_port, argv[1], &svc)) { out("look-up failed\n"); return (1); }
	} else {
		u64 t;

		mach_port_allocate(mach_task_self_, 1, &svc);
		mach_port_insert_right(mach_task_self_, svc, svc, 20 /* MAKE_SEND */);
		pthread_create(&t, 0, serve, (void *)(u64)svc);
	}
	clear();
	kr = rpc(svc, 0x18, 10050, 0x1513);
	if (kr || !(m[0] & 0x80000000)) { out("checkin failed\n"); return (1); }
	sess = m[7];
	if (argc > 3) { components(sess); return (0); }	/* Apple's 26.7.2 daemon dies on the CLV request: components on their own */

	clear(); m[8] = 0; m[9] = 3; for (i = 0; "CLVCacheable"[i]; i++) ((char *)(m + 10))[i] = "CLVCacheable"[i];
	kr = rpc(sess, 0x128, 10011, 0x1513);
	handle = m[9];
	out("10011 CLVCacheable kr "); snum(kr); out(" ret "); snum((int)m[8]); out(" handle "); out(handle ? "set" : "0"); out("\n");
	for (i = 1; i <= 2; i++) {
		clear(); m[8] = 1; m[9] = handle; m[10] = i;
		kr = rpc(sess, 0x2c, 10013, 0x1513);
		out("10013 GetData kind "); num(i); out(" id "); num(m[5]); out(" handle "); num(handle); out(" kr "); snum(kr); out(" size "); num(m[1]); out(" status "); snum((int)m[14]); out(" count "); num(m[13]); out("\n");
		if (!kr && m[1] == 0x3c && m[13]) table((const u8 *)(*(u64 *)(m + 7)), m[13]);
	}

	components(sess);

	/* ServerStatus: the arguments go out of line; a root caller gets the text */
	{
		static const char args[] = "";

		clear(); m[6] = 1; *(u64 *)(m + 7) = (u64)args; m[9] = 0x01000100; m[10] = 1; m[12] = 1; m[13] = 1;
		kr = rpc(sess, 0x38, 10051, 0x80001513);
		out("10051 ServerStatus kr "); snum(kr); out(" size "); num(m[1]); out(" flag "); num(m[14] & 0xff); out(" bytes "); out(m[13] ? "some" : "none"); out("\n");
		if (!kr && m[1] == 0x3c && m[13]) { write(1, (const void *)(*(u64 *)(m + 7)), m[13]); out("\n"); }
	}
	return (0);
}
