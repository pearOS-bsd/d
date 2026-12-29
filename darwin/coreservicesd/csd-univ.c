/* csd-univ SERVICE [UID]: a CarbonCore client of coreservicesd that connects the way CarbonCore does (check-in 10050, task identity token, 10054 with flags 7) and
 * prints the universe it gets: the header, the root table and the allocation table (domains x segments), the session root entry, the FileIDTree root and every
 * volume record with its strings.  Segments that are not mapped yet are asked for with 10052, like CarbonCore's callback.  Run it against Apple's coreservicesd and
 * ours and diff the output.  Plain C, no Apple header. */
typedef unsigned int u32;
typedef unsigned long u64;
typedef unsigned char u8;
extern u32 bootstrap_port;
extern int bootstrap_look_up(u32 bp, const char *name, u32 *port);
extern int mach_msg(void *msg, int opt, u32 ssz, u32 rsz, u32 rname, u32 to, u32 notify);
extern long write(int fd, const void *buf, unsigned long n);
extern int mach_port_allocate(u32 task, u32 right, u32 *name);
extern int task_create_identity_token(u32 task, u32 *token);
extern u32 mach_task_self_;
extern u32 geteuid(void);
extern int mach_vm_region(u32 task, u64 *addr, u64 *size, int flavor, int *info, u32 *cnt, u32 *obj);
static void out(const char *s) { unsigned long n = 0; while (s[n]) n++; write(1, s, n); }
static void hex(u64 v, int digits) { char b[20]; int i; for (i = 0; i < digits; i++) b[i] = "0123456789abcdef"[(v >> (4 * (digits - 1 - i))) & 15]; b[digits] = 0; out(b); }
static u32 rp, svc, sess, uid;
static const u32 BS[4] = { 8, 0x40, 0x200, 0x1000 };
static u64 *root; static u8 *info;

static int rpc(u32 *m, u32 dest, u32 size, u32 id, u32 bits)
{
	m[0] = bits; m[1] = size; m[2] = dest; m[3] = rp; m[4] = 0; m[5] = id;
	return (mach_msg(m, 1 | 2 | 0x40, size, 1024 * 4, rp, 5000, 0));
}

static u8 *addr_of(u32 ref)
{
	u32 d = (ref >> 29) & 3, s = (ref >> 23) & 0x3f;
	static u32 m[1024];
	int i;
	if (!root[d * 64 + s]) {
		for (i = 0; i < 1024; i++) m[i] = 0;
		m[8] = uid; m[9] = ref & ~0x7fffffu;
		rpc(m, sess, 0x28, 10052, 0x1513);
		out("  map "); hex(ref & ~0x7fffffu, 8); out(" -> "); hex(m[9] & 0xff, 2); out(" ret "); hex(m[8], 8); out(" table now "); hex(root[d * 64 + s], 16); out(" size "); hex(m[1], 8); out("\n");
	}
	if (!root[d * 64 + s]) return (0);
	return ((u8 *)root[d * 64 + s] + (u64)BS[d] * (ref & 0x7fffff));
}

static void dump(const char *what, u8 *p, u32 n)
{
	u32 i, j;
	out(what); out(" "); hex((u64)p & 0xfff, 3); out(":\n");
	for (i = 0; i < n; i += 16) {
		int z = 1;
		for (j = 0; j < 16 && i + j < n; j++) if (p[i + j]) z = 0;
		if (z) continue;
		out("  "); hex(i, 4); out(":");
		for (j = 0; j < 16 && i + j < n; j++) { out(" "); hex(p[i + j], 2); }
		out("\n");
	}
}

/* a directory's entries live in one chain sorted by hash; above 16 entries Apple indexes the chain by a tree of hash nibbles (bit 31 of a reference: a 16-way node) */
static u32 first_entry(u32 ref, int depth)
{
	u32 i, r;
	u32 *n;

	if ((int)ref >= 0 || depth > 8) return (ref);
	n = (u32 *)addr_of(ref & 0x7fffffffu);
	for (i = 0; n && i < 16; i++) if (n[i] && (r = first_entry(n[i], depth + 1)) != 0) return (r);
	return (0);
}
static void show_tree(u32 ref, int depth)
{
	u32 i;
	u32 *n;

	if ((int)ref >= 0 || depth > 8) return;
	n = (u32 *)addr_of(ref & 0x7fffffffu);
	for (i = 0; n && i < 16; i++) if (n[i]) {
		u32 *e = (int)n[i] >= 0 ? (u32 *)addr_of(n[i]) : 0;
		out("    depth "); hex(depth, 1); out(" nibble "); hex(i, 1);
		if (e) { out(" first hash "); hex(e[0], 8); }
		out((int)n[i] < 0 ? " subtree\n" : "\n");
		show_tree(n[i], depth + 1);
	}
}
/* 40 entries below csdmany: the head reference of the directory, its tree and the chain */
static void many(u32 *m, u8 *vr)
{
	u32 i, k, n, *e, ref, c = 0;
	u8 *dir = 0;

	for (k = 0; k < 40; k++) {
		char path[] = "csdmany/f00";
		u32 pl = 11;

		path[9] = (char)('0' + k / 10); path[10] = (char)('0' + k % 10);
		for (i = 0; i < 1024; i++) m[i] = 0; m[8] = uid; m[9] = 0xff9c; m[10] = 2; m[12] = pl + 1;
		for (i = 0; i < pl; i++) ((char *)(m + 13))[i] = path[i];
		rpc(m, sess, 0x38 + ((pl + 4) & ~3u), 17033, 0x1513);
	}
	ref = vr ? first_entry(*(u32 *)(addr_of(*(u32 *)(vr + 0x18)) + 0x18), 0) : 0;
	for (n = 0; ref && n < 200; n++) {
		e = (u32 *)addr_of(ref);
		if (!e) break;
		if ((e[0] & 0x3ff) == 7) { u8 *nm = addr_of(e[1]); if (nm && nm[0] == 'c' && nm[3] == 'm') dir = (u8 *)e; }
		ref = e[3];
	}
	if (!dir) { out("csdmany not found\n"); return; }
	out("csdmany head "); out((int)*(u32 *)(dir + 0x18) < 0 ? "tree\n" : "chain\n");
	show_tree(*(u32 *)(dir + 0x18), 0);
	ref = first_entry(*(u32 *)(dir + 0x18), 0);
	while (ref && c < 100) {
		u8 *nm;

		e = (u32 *)addr_of(ref);
		if (!e) break;
		nm = addr_of(e[1]);
		out("  "); hex(e[0], 8); out(" "); if (nm) for (i = 0; i < (e[0] & 0x3ff) && i < 8; i++) { char ch[2]; ch[0] = (char)nm[i]; ch[1] = 0; out(ch); }
		out("\n"); ref = e[3]; c++;
	}
	out("entries "); hex(c, 4); out("\n");
}

/* addresses of a universe differ per run: print refs and the contents, with pointers into the universe not printed */
#ifdef CSD_LIB
int csd_univ_many;
int csd_univ_run(u32 service, u32 u)
#else
int main(int argc, char **argv)
#endif
{
	static u32 m[1024];
	u32 token = 0, i, d, s, vref;
	u64 *H;
	u8 *rent, *fr;
	int kr;

#ifdef CSD_LIB
	uid = u; svc = service;
#else
	uid = geteuid();
	if (argc > 2) { uid = 0; for (i = 0; argv[2][i]; i++) uid = uid * 10 + (argv[2][i] - '0'); }
	kr = bootstrap_look_up(bootstrap_port, argc > 1 ? argv[1] : "com.apple.CoreServices.coreservicesd", &svc);
	if (kr) { out("look-up failed\n"); return (1); }
#endif
	mach_port_allocate(mach_task_self_, 1, &rp);
	for (i = 0; i < 1024; i++) m[i] = 0;
	kr = rpc(m, svc, 0x18, 10050, 0x1513);
	out("checkin kr "); hex((u32)kr, 8); out("\n");
	if (kr || !(m[0] & 0x80000000)) return (1);
	sess = m[7];
	kr = task_create_identity_token(mach_task_self_, &token);
	out("token kr "); hex((u32)kr, 8); out("\n");
	for (i = 0; i < 1024; i++) m[i] = 0;
	m[6] = 1; m[7] = token; m[9] = 0x00130000; m[11] = 1; m[12] = uid; m[13] = 7;
	kr = rpc(m, sess, 0x38, 10054, 0x80001513);
	out("10054 kr "); hex((u32)kr, 8); out(" size "); hex(m[1], 8); out(" ret "); hex(m[8], 8); out(" addr "); out(m[9] || m[10] ? "set" : "0"); out(" flag "); hex(m[11] & 0xff, 2); out("\n");
	if (kr || !(m[9] | m[10])) return (0);
	H = (u64 *)(((u64)m[10] << 32) | m[9]);
#ifndef CSD_LIB
	if (argc > 3 && argv[3][0] != '/' && argv[3][0] != 'm') {	/* scan: header-only requests for ids 17019 .. 17040: which ones answer, with what size */
		u32 id;

		for (id = 17019; id < 17041; id++) {
			for (i = 0; i < 1024; i++) m[i] = 0;
			kr = rpc(m, sess, 0x18, id, 0x1513);
			out("scan "); hex(id, 5); out(" kr "); hex((u32)kr, 8); out(" size "); hex(m[1], 8); out(" ret "); hex(m[8], 8); out("\n");
		}
		return (0);
	}
#endif
	out("H: "); for (i = 0; i < 9; i++) { out(" "); hex(H[i], 16); } out("\n");
	root = (u64 *)H[0];
	out("H+0x10 ref(info) "); hex(*(u32 *)((u8 *)H + 0x10), 8); out(" +0x14 "); hex(*(u32 *)((u8 *)H + 0x14), 8); out(" +0x28 "); hex(*(u32 *)((u8 *)H + 0x28), 8); out(" +0x2c "); hex(*(u32 *)((u8 *)H + 0x2c), 8);
	out(" +0x38 "); hex(H[7], 8); out(" +0x40 "); hex(*(u32 *)((u8 *)H + 0x40), 8); out("\n");
	{
		u64 a = 0x100000000UL, sz; int bi[16]; u32 cnt, on;
		out("regions above 4G (client side):\n");
		for (;;) {
			cnt = 9;
			if (mach_vm_region(mach_task_self_, &a, &sz, 9, bi, &cnt, &on) != 0 || a >= 0x7ff000000000UL) break;
			if (a >= 0x200000000UL && a < 0x300000000UL) { out("  "); hex(a, 12); out(" size "); hex(sz, 8); out(" prot "); hex(bi[0], 1); out("\n"); if (sz <= 0x100000) dump(" region", (u8 *)a, sz > 0x2000 ? 0x2000 : (u32)sz); }
			a += sz;
		}
	}
	info = addr_of(*(u32 *)((u8 *)H + 0x10));
	if (!info) out("info table not mapped (darwinator: 2 MB memory entry)\n");
	out("mapped segments (domain/segment: entries free / hint):\n");
	for (d = 0; d < 4 && info; d++) for (s = 0; s < 64; s++) {
		u32 *e = (u32 *)(info + d * 0x400 + s * 0x10);
		if (root[d * 64 + s] || e[0] || e[1]) { out("  "); hex(d, 1); out("/"); hex(s, 2); out(" mapped "); hex(root[d * 64 + s] ? 1 : 0, 1); out(" free "); hex(e[0], 8); out(" hint "); hex(e[1], 8); out("\n"); }
	}
	rent = (u8 *)H[3];
	dump("session root entry", rent, 0x14);
	vref = *(u32 *)(rent + 4);
	out("FileIDTree root ref "); hex(vref, 8); out("\n");
	fr = addr_of(vref);
	if (!fr) { out("no root entry\n"); return (0); }
	dump("FileIDTree root entry (0x5c)", fr, 0x5c);
	{
		u32 v = *(u32 *)(fr + 0x48), n = 0;
		while (v && n < 16) {
			u8 *r = addr_of(v);
			u32 k;
			out("volume ref "); hex(v, 8); out("\n");
			if (!r) break;
			dump("volume record (0x15c)", r, 0x15c);
			for (k = 0; k < 0x15c; k += 4) {	/* string refs: print what they point to */
				u32 x = *(u32 *)(r + k);
				if ((k == 0xb0 || k == 0xb4) && x) { u8 *sp = addr_of(x); out("  string at +"); hex(k, 3); out(": "); if (sp) out((char *)sp); out("\n"); }
			}
			v = *(u32 *)(r + 0xc); n++;
		}
	}
	/* the FileIDTree requests that Launch Services and CarbonCore send */
	{
		u32 dev = 0, v = *(u32 *)(fr + 0x48);

		if (v) { u8 *r = addr_of(v); if (r) dev = *(u32 *)(r + 0x88); }
		for (i = 0; i < 1024; i++) m[i] = 0; m[8] = uid;
		kr = rpc(m, sess, 0x24, 17024, 0x1513); out("17024 InitService kr "); hex((u32)kr, 8); out(" ret "); hex(m[8], 8); out(" flag "); hex(m[9] & 0xff, 2); out("\n");
		for (i = 0; i < 1024; i++) m[i] = 0; m[8] = uid; m[9] = dev;
		kr = rpc(m, sess, 0x28, 17025, 0x1513); out("17025 GetVRefNumForDevice dev "); hex(dev, 8); out(" kr "); hex((u32)kr, 8); out(" size "); hex(m[1], 8); out(" ret "); hex(m[8], 8); out(" vref "); hex(m[9] & 0xffff, 4); out(" ok "); hex(m[10] & 0xff, 2); out("\n");
		for (i = 0; i < 1024; i++) m[i] = 0; m[8] = uid; m[10] = 2; m[11] = '/';
		kr = rpc(m, sess, 0x30, 17026, 0x1513); out("17026 GetVRefNumForMountPath / kr "); hex((u32)kr, 8); out(" size "); hex(m[1], 8); out(" ret "); hex(m[8], 8); out(" vref "); hex(m[9] & 0xffff, 4); out(" ok "); hex(m[10] & 0xff, 2); out("\n");
		for (i = 0; i < 1024; i++) m[i] = 0; m[8] = uid; m[9] = 0xff9c; m[11] = 9;
		{ const char *nm = "Untitled"; for (i = 0; i < 8; i++) ((char *)(m + 12))[i] = nm[i]; }
		m[0x3c / 4] = 0x6b2b8fddu; m[0x44 / 4] = 0x2e7f6588u; m[0x50 / 4] = 0x4244; m[0x54 / 4] = 0x4000; m[0x58 / 4] = 0x6375;
		kr = rpc(m, sess, 0x5c, 17027, 0x1513); out("17027 InitVCBFields kr "); hex((u32)kr, 8); out(" size "); hex(m[1], 8); out(" ret "); hex(m[8], 8); out(" flag "); hex(m[9] & 0xff, 2); out("\n");
		for (i = 0; i < 1024; i++) m[i] = 0; m[8] = uid; m[9] = 0xff9c; m[10] = 0x00000800; m[11] = 0;
		/* 17033: make the entries of a path, then print the chains along it (hash, flags, id, name) */
		{
			const char *path = "System/Library/CoreServices/Finder.app";
#ifndef CSD_LIB
			if (argc > 3 && argv[3][0] == 'm') { many(m, v ? addr_of(v) : 0); return (0); }
			if (argc > 3) path = argv[3] + 1;	/* /a/path: the path to make entries of (below "/") */
#else
			if (csd_univ_many) { many(m, v ? addr_of(v) : 0); return (0); }
#endif
			u32 n = 0; while (path[n]) n++; n++;
			u32 al = (n + 3) & ~3u, par, ref;
			u8 *vr = v ? addr_of(v) : 0, *cur = vr;
			const char *p = path;

			for (i = 0; i < 1024; i++) m[i] = 0; m[8] = uid; m[9] = 0xff9c; m[10] = 2; m[12] = n;
			cur = vr ? addr_of(*(u32 *)(vr + 0x18)) : 0;
			for (i = 0; i < n; i++) ((char *)(m + 13))[i] = path[i];
			m[(0x34 + al) / 4] = 0;
			kr = rpc(m, sess, 0x38 + al, 17033, 0x1513); out("17033 GetByRelativePath kr "); hex((u32)kr, 8); out(" size "); hex(m[1], 8); out(" id "); hex(m[9], 8); out(" ok "); hex(m[11] & 0xff, 2); out("\n");
			(void)par;
			out("  root chain head "); hex(vr ? *(u32 *)(vr + 0x18) : 0, 8); out(" cur "); out(cur ? "set" : "null"); out("\n");
			while (cur && *p) {
				u32 len = 0, c = 0;

				while (p[len] && p[len] != '/') len++;
				ref = first_entry(*(u32 *)(cur + 0x18), 0);
				out("  chain below node "); hex(*(u32 *)(cur + 0x1c), 4); out(":");
				cur = 0;
				while (ref && (int)ref >= 0 && c < 8) {
					u32 *e = (u32 *)addr_of(ref);
					u8 *nm;

					if (!e) break;
					nm = addr_of(e[1]);
					out(" ["); hex(e[0], 8); out(" "); hex(e[4], 8); out(" id "); hex(e[7], 4); out(" "); if (nm) { u32 q; for (q = 0; q < (e[0] & 0x3ff) && q < 40; q++) { char ch[2]; ch[0] = (char)nm[q]; ch[1] = 0; out(ch); } } out("]");
					if (nm && (e[0] & 0x3ff) == len) { u32 q, same = 1; for (q = 0; q < len; q++) if (nm[q] != (u8)p[q]) same = 0; if (same) cur = (u8 *)e; }
					ref = e[3]; c++;
				}
				out("\n");
				p += len; while (*p == '/') p++;
			}
		}
		/* the transactions of file operations and the enumeration cache (17033, 17036-17039): argv[4] = "tx" */
#ifndef CSD_LIB
		if (argc > 4) {
			u32 fid, dirid, k, tid, pl;
			static const char *dirp = "root/csdtx", *a = "root/csdtx/a", *b = "root/csdtx/b";

#define PATH33(P) do { for (i = 0; i < 1024; i++) m[i] = 0; m[8] = uid; m[9] = 0xff9c; m[10] = 2; for (pl = 0; (P)[pl]; pl++) ((char *)(m + 13))[pl] = (P)[pl]; m[12] = pl + 1; \
	kr = rpc(m, sess, 0x38 + ((pl + 4) & ~3u), 17033, 0x1513); out("17033 "); out(P); out(" ret "); hex(m[8], 8); out(" id "); hex(m[9], 8); out(" ok "); hex(m[11] & 0xff, 2); out("\n"); } while (0)
			PATH33(dirp); dirid = m[9];
			PATH33(a); fid = m[9];
			for (i = 0; i < 1024; i++) m[i] = 0;
			{	/* BeginTransaction(uid, 0, vref, directory, "a", 0, "b", 1024, 1024): rename a to b */
				u8 *mb = (u8 *)m;

				m[7] = 1; m[8] = uid; m[10] = 0xff9c; m[11] = dirid; m[13] = 2; mb[0x38] = 'a';
				*(u32 *)(mb + 0x3c) = 0; *(u32 *)(mb + 0x44) = 2; mb[0x48] = 'b'; *(u32 *)(mb + 0x4c) = 1024; *(u32 *)(mb + 0x50) = 1024;
				kr = rpc(m, sess, 0x54, 17037, 0x1513);
				out("17037 kr "); hex((u32)kr, 8); out(" size "); hex(m[1], 8); out(" counts "); hex(m[18], 8); out(" "); hex(m[19], 8); out(" exists "); hex(m[20] & 0xff, 2); out(" ok "); hex(m[21] & 0xff, 2);
				tid = m[17];
				if (m[1] == 0x58) {
					if (m[10]) { out(" from "); out((const char *)*(u64 *)(m + 7)); }
					if (m[14]) { out(" to "); out((const char *)*(u64 *)(m + 11)); }
				}
				out("\n");
			}
			for (k = 0; k < 2; k++) {	/* EndTransaction: success, then again (the record stays until it is ended with a failure) */
				for (i = 0; i < 1024; i++) m[i] = 0; m[7] = 1; m[8] = tid; m[9] = k;
				kr = rpc(m, sess, 0x28, 17038, 0x1513); out("17038 end result "); hex(k, 1); out(" kr "); hex((u32)kr, 8); out(" flag "); hex(m[9] & 0xff, 2); out("\n");
			}
			for (i = 0; i < 1024; i++) m[i] = 0; m[7] = 1; m[8] = 0x7fffffff;
			kr = rpc(m, sess, 0x28, 17038, 0x1513); out("17038 end unknown id flag "); hex(m[9] & 0xff, 2); out("\n");
			PATH33(b); out(m[9] == fid ? "  b has the id a had\n" : "  b has another id\n");
			PATH33(a); out(m[9] == fid ? "  a still has its id\n" : "  a is a new entry\n");
			for (k = 0; k < 2; k++) {	/* AddEnumerationCacheEntry(uid, vref, directory, value, data), UpdateDirCache(uid, vref, directory, "") */
				static u32 data[5] = { 20, 2, 12, 0, 2 };
				u32 id = k ? 17036 : 17039;

				for (i = 0; i < 1024; i++) m[i] = 0;
				m[6] = 1; *(u64 *)(m + 7) = (u64)data; m[9] = 0x01000100; m[10] = sizeof data; m[12] = 1; m[13] = uid; m[14] = 0xff9c; m[15] = dirid;
				if (k) m[16] = 0; else { m[16] = 7; m[17] = sizeof data; }
				if (k) { m[10] = 0; *(u64 *)(m + 7) = 0; }
				kr = rpc(m, sess, k ? 0x44 : 0x48, id, 0x80001513); hex(id, 4); out(k ? " UpdateDirCache" : " AddEnumerationCacheEntry"); out(" kr "); hex((u32)kr, 8); out(" size "); hex(m[1], 8); out(" flag "); hex(m[9] & 0xff, 2); out("\n");
			}
		}
#endif
		for (i = 0; i < 1024; i++) m[i] = 0;
		kr = rpc(m, sess, 0x18, 17023, 0x1513); out("17023 GetBootGUID kr "); hex((u32)kr, 8); out(" size "); hex(m[1], 8); out(" flag "); hex(m[25] & 0xff, 2); out("\n");
		for (i = 0; i < 1024; i++) m[i] = 0;
		kr = rpc(m, sess, 0x18, 17020, 0x1513); out("17020 GetCurrentFModWatchEventID kr "); hex((u32)kr, 8); out(" size "); hex(m[1], 8); out("\n");
		if (v) { u8 *r = addr_of(v); if (r) { out("volume vref now "); hex(*(u32 *)(r + 0x4c), 8); out("\n"); dump("volume record after the requests", r, 0x15c); } }
	}
	return (0);
}
