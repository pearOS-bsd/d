/* coreservicesd for pearOS: the CarbonCore server of macOS 26.7.2 (/System/Library/CoreServices/coreservicesd, Mach service com.apple.CoreServices.coreservicesd,
 * job com.apple.coreservicesd).  It is NOT the Launch Services daemon: lsd and launchservicesd serve the Launch Services database and the open requests (LaunchServices repo);
 * coreservicesd serves CarbonCore: the per-user session, the shared FileIDTree "universe" (volume ids), the shared cache and the seeds.
 * Wire (MIG, decompiled from CarbonCore 26.7.2, research/docs/COREServicesD-WIRE.md): four subsystems on the one service,
 *   SharedCacheSession 10010-10019 (GetSessionUID, Cacheable*, FindService), SharedCache 10050-10054 (checkin, status, universe map/disconnect/init),
 *   CSSeed 13004-13008, FileIDTreeStorageServer 17020-17039.
 * Done here: 10050 check-in, 10010, 10019, the universe (10054 connect, 10052 map a segment, 10053 disconnect) with the FileIDTree root and the volume records; every other id gets no reply, like Apple's.
 * Written from the wire and from the decompiled behaviour, no Apple code.  Usage: coreservicesd [SERVICE-NAME] (default com.apple.CoreServices.coreservicesd); CSD_LOG=1 logs requests. */
typedef unsigned int u32;
typedef unsigned long u64;
typedef unsigned char u8;
typedef unsigned short u16;
extern u32 bootstrap_port;
extern int bootstrap_check_in(u32 bp, const char *name, u32 *port);
extern int mach_msg(void *msg, int opt, u32 ssz, u32 rsz, u32 rname, u32 to, u32 notify);
extern long write(int fd, const void *buf, unsigned long n);
extern int mach_port_allocate(u32 task, u32 right, u32 *name);
extern int mach_port_insert_member(u32 task, u32 name, u32 pset);
extern int mach_port_deallocate(u32 task, u32 name);
extern char *getenv(const char *);
extern void mach_msg_destroy(void *msg);
extern u32 mach_task_self_;
extern int mach_vm_allocate(u32 task, u64 *addr, u64 size, int flags);
extern int mach_make_memory_entry_64(u32 task, u64 *size, u64 off, int prot, u32 *entry, u32 parent);
extern int mach_vm_map(u32 task, u64 *addr, u64 size, u64 mask, int flags, u32 obj, u64 off, int copy, int cur, int max, int inh);
extern int task_identity_token_get_task_port(u32 token, int flavor, u32 *port);
extern void *calloc(unsigned long n, unsigned long sz);
extern long random(void);
extern int getfsstat(void *buf, int bufsize, int flags) __asm("_getfsstat$INODE64");
extern int getattrlist(const char *path, void *al, void *buf, unsigned long size, unsigned long opts);
extern long pathconf(const char *path, int name);
extern u64 vm_page_size;
extern int statfs64(const char *path, void *buf) __asm("_statfs$INODE64");

/* struct statfs of macOS (64-bit inodes), 0x878 bytes */
#define SF_SIZE 0x878
#define MNT_NOWAIT 2
#define RCV_OPT (2 | 0x100000 | 0x03000000)	/* receive, large, audit trailer */
#define NSESS 256
static struct { u32 uid, port; } sess[NSESS];
static u32 pset;
static int logon;

static void out(const char *s) { unsigned long n = 0; while (s[n]) n++; write(2, s, n); }
static void hex(u64 v, int digits) { char b[20]; int i; for (i = 0; i < digits; i++) b[i] = "0123456789abcdef"[(v >> (4 * (digits - 1 - i))) & 15]; b[digits] = 0; out(b); }
static int streq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static unsigned long slen(const char *s) { unsigned long n = 0; while (s[n]) n++; return n; }
static void mcopy(void *d, const void *s, unsigned long n) { u8 *a = d; const u8 *b = s; while (n--) *a++ = *b++; }
static void mzero(void *d, unsigned long n) { u8 *a = d; while (n--) *a++ = 0; }

/* ---- the universe: blocks, segments, entries ------------------------------------------------------------------------------------------------------------------ */
/* CarbonCore: GetDomainBlockSize, __SCUniverseGetAmountOfEntriesForSegment, __SCUniverseAllocateEntry, __SCUniverseReserveEntriesInSegment, __SCUniverseGetEntryAddress */
struct seginfo { u32 freec, hint; u64 bm; };	/* free blocks, first block to look at, bitmap of used blocks (a server address, as Apple's) */
struct univ {
	u64 *t0;			/* server addresses of the segments [domain * 64 + segment] */
	struct seginfo *info;		/* allocation state, 4 * 64 entries, in the universe */
	u32 ref_info;
	u32 ref_root;
	u8 *rootent;			/* session root entry (0x14 bytes); +4 is the reference of the FileIDTree root */
	u32 uid;
	int used;
};
static u32 dom_bs(u32 d) { static const u32 t[3] = { 8, 0x40, 0x200 }; return (d < 3 ? t[d] : 0x1000); }
static u32 seg_entries(u32 s) { return 512u << (s < 14 ? s : 14); }
static u32 mkref(u32 d, u32 s, u32 i) { return (d << 29) | (s << 23) | i; }

/* returns 1 and the first index when `count` consecutive blocks are free from the hint on (the bitmap is a plain array of 32-bit words) */
static int reserve(struct seginfo *si, u32 entries, u32 count, u32 *idx)
{
	u32 *bm = (u32 *)si->bm, p = si->hint, first = p, firstset = 0, lim, run, k;

	if (count > entries) return (0);
	lim = entries - count + 1;
	if (!(p < lim)) return (0);
	do {
		if (count == 0) break;
		run = 0;
		while (!((bm[(p + run) >> 5] >> ((p + run) & 31)) & 1)) {
			if (!firstset) { first = p; firstset = 1; }
			run++;
			if (run >= count) goto found;
		}
		p += run + 1;
	} while (p < lim);
	return (0);
found:
	for (k = 0; k < count; k++) bm[(p + k) >> 5] |= 1u << ((p + k) & 31);
	si->freec -= count;
	si->hint = (firstset && first < p) ? first : p + count;
	*idx = p;
	return (1);
}
static int newseg_raw(struct univ *U, u32 d, u32 s, struct seginfo *si)
{
	u64 a = 0;
	u32 e = seg_entries(s);

	if (mach_vm_allocate(mach_task_self_, &a, (u64)dom_bs(d) * e, 1) != 0 || !a) return (0);
	si->freec = e; si->hint = 0; si->bm = (u64)calloc((e + 31) >> 5, 4);
	U->t0[d * 64 + s] = a;
	return (1);
}
static u8 *seg_new(struct univ *U, u32 d, u32 s)
{
	if (s >= 64 || U->t0[d * 64 + s]) return ((u8 *)U->t0[d * 64 + s]);
	if (!newseg_raw(U, d, s, &U->info[d * 64 + s])) return (0);
	return ((u8 *)U->t0[d * 64 + s]);
}
static u8 *univ_addr(struct univ *U, u32 ref)
{
	u32 d = (ref >> 29) & 3, s = (ref >> 23) & 0x3f, i = ref & 0x7fffff;
	u64 b;

	if (!ref) return (0);
	b = U->t0[d * 64 + s];
	if (!b || i >= seg_entries(s)) return (0);
	return ((u8 *)b + (u64)dom_bs(d) * i);
}
/* the domain and number of blocks with the least waste for `size` bytes (blocks per entry < 32; later domains win a tie) */
static int pick(u32 size, u32 *dom, u32 *cnt)
{
	u32 d, best = 0x1000, bd = 0, bc = 0;

	if (size >= 0x4000) { *dom = 3; *cnt = (size + 0xfff) >> 12; return (1); }
	for (d = 0; d < 4; d++) {
		u32 bs = dom_bs(d), c = (size + bs - 1) / bs, w = bs * c - size;
		if (w <= best && c < 0x20) { bd = d; bc = c; best = w; }
	}
	*dom = bd; *cnt = bc;
	return (bc != 0);
}
static u8 *univ_alloc(struct univ *U, u32 size, u32 *ref)
{
	u32 d, c, s;

	if (!size || !pick(size, &d, &c)) return (0);
	for (s = 0; s < 64; s++) {
		struct seginfo *si = &U->info[d * 64 + s];
		u32 idx;
		u8 *base = (u8 *)U->t0[d * 64 + s];

		if (!base) base = seg_new(U, d, s);
		if (!base) return (0);
		if (si->freec < c) continue;
		if (c == 1) {		/* one block: the first clear bit from the hint */
			u32 *bm = (u32 *)si->bm, i, e = seg_entries(s);

			for (i = si->hint; i < e; i++) if (!((bm[i >> 5] >> (i & 31)) & 1)) break;
			if (i >= e) continue;
			bm[i >> 5] |= 1u << (i & 31); si->freec--; si->hint = i + 1; idx = i;
		} else if (!reserve(si, seg_entries(s), c, &idx)) continue;
		if (ref) *ref = mkref(d, s, idx);
		return (base + (u64)dom_bs(d) * idx);
	}
	return (0);
}
static u32 g_page;
static int univ_create(struct univ *U, u32 uid)
{
	struct seginfo local;
	u64 base = 0;
	u32 i0, i1;
	u64 pg = vm_page_size;

	mzero(U, sizeof *U);
	U->uid = uid;
	/* CarbonCore: the root table (4 domains x 64 segments x 8 bytes) and the allocation table (4 x 64 x 16 bytes) live in the first segment of domain 3 (blocks of 0x1000;
	   the table takes 4 blocks there, the allocation table the fifth: reference 0x60000004 as in Apple's); the system's segment 0 is mapped like any other */
	if (mach_vm_allocate(mach_task_self_, &base, (u64)dom_bs(3) * seg_entries(0), 1) != 0 || !base) return (0);
	local.freec = seg_entries(0); local.hint = 0; local.bm = (u64)calloc((seg_entries(0) + 31) >> 5, 4);
	if (!reserve(&local, seg_entries(0), 4, &i0) || !reserve(&local, seg_entries(0), 1, &i1)) return (0);
	U->t0 = (u64 *)(base + (u64)dom_bs(3) * i0);
	U->t0[3 * 64 + 0] = base;
	U->info = (struct seginfo *)(base + (u64)dom_bs(3) * i1);
	U->info[3 * 64 + 0] = local;
	U->ref_info = mkref(3, 0, i1);
	/* the session root entry: 0x14 bytes, zero */
	U->rootent = univ_alloc(U, 0x14, &U->ref_root);
	if (!U->rootent) return (0);
	mzero(U->rootent, 0x14);
	g_page = (u32)pg;
	return (1);
}

/* ---- node-id trees: _FSNodeEntry_InitFileIDTree and _FSNodeEntry_GetNodeIDMasterReference ------------------------------------------------------------------------------- */
static int tree_init(struct univ *U, u32 *t)
{
	u32 r = 0;
	u8 *n = univ_alloc(U, 0x40, &r);

	if (!n || !r) return (0);
	mzero(n, 0x40);
	t[0] = 7; t[1] = t[2] = t[3] = t[4] = t[5] = t[6] = t[7] = 0;
	t[8] = r | 0x80000000u;
	return (1);
}
static u32 *tree_slot(struct univ *U, u32 *t, u32 key)
{
	u32 d = t[0] & 7, top = t[d + 1], lev, ref;
	int shift, grown = 0;
	u8 *node;
	u32 *slot = 0;
	int cnt, bits;

	if (d == 0) lev = 0;
	else {
		u32 k;

		shift = 0x20 - 4 * d;
		for (k = 0; k < d; k++) {
			if ((key >> (shift & 0x1f)) == 0) {
				lev = d + grown;	/* grown <= 0: depth after the growth steps made so far */
				if (lev > 7) return (0);
				goto found;
			}
			{
				u32 r = 0;
				u8 *nn = univ_alloc(U, 0x40, &r);

				if (!nn) return (0);
				r |= 0x80000000u;
				mzero(nn, 0x40);
				*(u32 *)nn = top;			/* the old top node hangs below the new one */
				t[(d - 1) + grown + 1] = r;
				t[0] = (t[0] & ~7u) | (u32)((int)(d - 1) + grown);
				top = r; grown--; shift += 4;
			}
		}
		lev = 0;
	}
found:
	node = univ_addr(U, top & 0x7fffffffu);
	if (!node || !(top & 0x80000000u)) return (0);
	bits = (int)lev * -4 + 0x1c;
	cnt = 8 - (int)lev;
	do {
		slot = (u32 *)(node + (u64)((key >> (bits & 0x1f)) & 0xf) * 4);
		ref = *slot;
		if (cnt != 1 && ref == 0) {
			u32 r = 0;
			u8 *nn = univ_alloc(U, 0x40, &r);

			if (!nn) return (0);
			mzero(nn, 0x40);
			ref = r | 0x80000000u;
			*slot = ref;
		}
		cnt--;
		if (!cnt) break;
		node = univ_addr(U, ref & 0x7fffffffu);
		bits -= 4;
	} while (node && (int)ref < 0);
	return (slot);
}

/* ---- the FileIDTree root, the volume records ----------------------------------------------------------------------------------------------------------------------- */
static u8 *fit_root(struct univ *U)
{
	u32 *rr = (u32 *)(U->rootent + 4), r = 0;
	u8 *e;

	if (*rr) return (univ_addr(U, *rr));
	e = univ_alloc(U, 0x5c, &r);
	if (!e) return (0);
	*rr = r;
	mzero(e, 0x5c);
	if (!tree_init(U, (u32 *)e) || !tree_init(U, (u32 *)(e + 0x24))) return (0);
	*(u64 *)(e + 0x48) = 0;
	*(u32 *)(e + 0x50) = 100;
	*(u64 *)(e + 0x54) = 0;
	return (univ_addr(U, *rr));
}
static u32 mkstring(struct univ *U, const char *s)
{
	u32 ref = 0;
	unsigned long n = s ? slen(s) : 0;
	u8 *p;

	if (!n) return (0);
	p = univ_alloc(U, (u32)n + 1, &ref);
	if (!p) return (0);
	mcopy(p, s, n + 1);
	return (ref);
}

static int skip_fs(const u8 *st)
{
	const char *t = (const char *)st + 0x48;
	return (streq(t, "autofs") || streq(t, "volfs") || streq(t, "fdesc") || streq(t, "devfs"));
}

/* ---- volume attributes from getattrlist: GetVolumeCapabilitiesByMountpointWithStafFSBuffer, GetVolumeSupportedAttributesByMountpoint, GetVolumeUUIDByMountpoint ---------------- */
struct attrlist_ { u16 bitmapcount, reserved; u32 commonattr, volattr, dirattr, fileattr, forkattr; };
struct volcaps { u32 len; u32 cap[4]; u32 valid[4]; u32 vattr[5], nattr[5]; };

static u32 valid_catalog_info(const u32 *a)	/* GetValidFSCatalogInfoBitmapFromVolumeAttrs (the validattr set: common, volume, dir, file, fork) */
{
	u32 c = a[0], d = a[2], f = a[3], r, x, nf = ~f;

	x = (c >> 4) & 0x3e0;
	r = x + 0x20400;
	if ((~c & 0x38000) != 0) r = x;
	x = ((c >> 2) & 0x80000) | (r + (((c >> 1) & 0x10) | ((c >> 4) & 8) | ((c & 0x40000) >> 0x11) | ((c >> 8) & 1)));
	r = x | 0x41800;
	if (((c >> 0xe) & 1) == 0) r = x;
	x = r | 0x400000;
	if ((~c & 0x1c38000) != 0) x = r;
	x = ((d & 2) << 0xc) | x;
	r = x | 0x4000;
	if ((nf & 0x600) != 0) r = x;
	x = r | 0x8000;
	if ((nf & 0x3000) != 0) x = r;
	return (x);
}
static u32 valid_volume_info(const u32 *a)	/* GetValidFSVolumeInfoBitmapFromVolumeAttrs */
{
	u32 c = a[0], v = a[1], x = (v >> 5) & 0x30, r = x + 0x40;

	if ((~v & 0x34) != 0) r = x;
	r = r + (((c >> 2) & 0x1000) | ((c >> 0xb) & 4) | ((c >> 9) & 3));
	x = r + 0x600;
	if ((v & 0x40) == 0) x = r;
	x = ((v & 2) << 0xd) | x;
	r = x | 0x2000;
	if ((~v & 0x24000) != 0) r = x;
	return (r);
}
/* the capability word of the volume record (+0x98), from the VOL_CAPABILITIES of the mount (decompiled from the vectorised code of CarbonCore; the terms are in the order of the
   code).  Returns 0 when getattrlist fails (the caller then uses the fallback). */
static int cap_word(const char *path, const u8 *st, u32 *out_flags, u32 *attrs_out)
{
	struct attrlist_ al = { 5, 0, 0, 0xc0020000u, 0, 0, 0 };
	struct volcaps b;
	u32 C0, C1, V0, V1, base, r;

	mzero(&b, sizeof b);
	if (getattrlist(path, &al, &b, 0x4c, 0x20) != 0) return (0);
	C0 = b.cap[0]; C1 = b.cap[1]; V0 = b.valid[0]; V1 = b.valid[1];
	if (attrs_out) mcopy(attrs_out, b.vattr, 40);
	base = (((C0 & V0 & 0x20000) + 1)) << 11;
	if ((C0 & 1) && (C0 & 0x4000) && (V0 & 0x4001) == 0x4001) {
		if (st[0x41] & 0x80) base |= 0x100000;
		else if ((~valid_catalog_info(b.vattr) & 0xafff9) == 0 && (~valid_volume_info(b.vattr) & 0x7673) == 0) base |= 0x100000;
	}
	r = base | (C0 & V0 & 1);
	r |= (C0 & 0x4000) ? ((V0 << 5) & 0x80000) : 0;
	r |= (C1 & 8) ? ((V1 << 4) & 0x80) : 0;
	r |= (C0 & 2) ? ((V0 << 3) & 0x10) : 0;
	r |= (C0 & 0x20) ? ((V0 & 0x20) << 9) : 0;
	r |= (C1 & 1) ? ((V1 << 1) & 2) : 0;
	r |= (C1 & 0x200) ? ((V1 << 4) & 0x2000) : 0;
	r |= (C1 & 0x20) ? ((V1 << 1) & 0x40) : 0;
	r |= (C1 & 0x10) ? ((V1 >> 2) & 4) : 0;
	r |= (C1 & 0x80) ? ((V1 << 2) & 0x200) : 0;
	r |= (C1 & 0x400) ? ((V1 << 5) & 0x8000) : 0;
	r |= (C0 & 0x400) ? (V0 & 0x400) : 0;
	r |= (C0 & 8) ? ((V0 << 5) & 0x100) : 0;
	r |= (C0 & 0x10) ? ((V0 & 0x10) << 0x11) : 0;
	if ((V0 & 0x100) && !(C0 & 0x100)) r &= ~0x800u;
	r |= (C0 & 0x200) ? ((V0 << 3) & 0x1000) : 0;
	r |= (C0 & 0x800) ? ((V0 << 5) & 0x10000) : 0;
	r |= (C0 & 4) ? ((V0 & 4) << 0xf) : 0;
	r |= (C0 & 0x1000) ? ((V0 >> 7) & 0x20) : 0;
	r |= (C0 & 0x40) ? ((V0 << 16) & 0x400000) : 0;
	r |= (C0 & 0x80) ? ((V0 << 16) & 0x800000) : 0;
	r |= (C1 & 0x1000) ? ((V1 << 6) & 0x40000) : 0;
	if (((C0 & 0x8000) && (V0 & 0x8000)) || (*(const u64 *)(st + 8) == ~0UL && *(const u64 *)(st + 0x18) == ~0UL)) r |= 0x1000000;
	r |= ((C0 & 0x2000) == 0x2000) ? ((V0 << 13) & 0x04000000) : 0;
	r |= ((C1 & 0x8000) == 0x8000) ? ((V1 << 10) & 0x02000000) : 0;
	r |= ((C0 & 0x10000) == 0x10000) ? ((V0 << 11) & 0x08000000) : 0;
	r |= ((C1 & 0x10000) == 0x10000) ? ((V1 << 13) & 0x20000000) : 0;
	r |= ((C1 & V1) << 12) & 0x40000000;
	if (C1 & 0x80000) r |= (V1 << 12) & 0x80000000u;
	*out_flags = r;
	return (1);
}

/* IsPairedBootVolume: the capabilities of "/" have VOL_CAP_FMT_VOL_GROUPS; the data volume is then a mount of its own that does not get a record */
static int paired_boot(void)
{
	static int v = -1;

	if (v < 0) {
		struct attrlist_ al = { 5, 0, 0, 0xc0020000u, 0, 0, 0 };
		struct volcaps b;

		mzero(&b, sizeof b);
		v = (getattrlist("/", &al, &b, 0x4c, 0x20) == 0 && (b.cap[0] & b.valid[0] & 0x01000000)) ? 1 : 0;
	}
	return (v);
}
#define DATA_MOUNT "/System/Volumes/Data"

/* _FSNode_SetFSSharedDeviceInfo, without the IOKit and DiskArbitration probes (flags 0x4000 and the media fields: not here yet) */
static void fill_info(struct univ *U, u8 *info, u8 *st)
{
	const char *mnton = (const char *)st + 0x58;
	const char *probe = mnton;
	u32 flags = 0, dev = *(const u32 *)(st + 0x30), cf = 0, attrs[10];
	long pc;
	u8 dst[SF_SIZE];

	if ((st[0x41] & 0x40) && paired_boot() && statfs64(DATA_MOUNT, dst) == 0 && streq(DATA_MOUNT, (const char *)dst + 0x58)) {
		dev = *(const u32 *)(dst + 0x30);
		*(u32 *)(st + 0x40) = (*(const u32 *)(dst + 0x40) & 0xffefbfffu) | 0x4000;
		probe = DATA_MOUNT;
	}
	mzero(info, 0x110);
	*(u32 *)(info + 4) = (u32)random();
	*(u32 *)(info + 0x78) = 2;
	if (cap_word(probe, st, &cf, attrs)) {
		*(u32 *)(info + 0x98) = cf | (streq((const char *)st + 0x48, "afpfs") ? 0 : 8);
		mcopy(info + 0x9c, attrs, 40);
		flags |= 0x80000000u | 0x40000000u;
	} else {
		cf = 0x810;
		if (streq((const char *)st + 0x48, "autofs")) cf = 0x810; else cf = ((pathconf(probe, 0xd) == 1) ? 0x8000u : 0) | 0x810;
		cf += (*(const u32 *)(st + 0x40) & 0x1000) * 2;
		*(u32 *)(info + 0x98) = cf | (streq((const char *)st + 0x48, "afpfs") ? 0 : 8);
		flags |= 0x80000000u;
	}
	{	/* ATTR_VOL_UUID */
		struct attrlist_ a = { 5, 0, 0, 0x80040000u, 0, 0, 0 };
		struct { u32 len; u8 uuid[16]; } b;

		mzero(&b, sizeof b);
		if (getattrlist(probe, &a, &b, 0x14, 0x20) == 0) { mcopy(info + 0xf8, b.uuid, 16); flags |= 0x1000000u; }
	}
	if (streq((const char *)st + 0x48, "mtmfs")) flags |= 0x400000u;
	/* the statfs copy (+0xc): _SetSharedStatFSBuffer */
	{
		u8 *c = info + 0xc;
		u32 blk;

		mcopy(c, st, 0x30);			/* bsize .. ffree */
		*(u32 *)(c + 0x30) = *(const u32 *)(st + 0x30); *(u32 *)(c + 0x34) = *(const u32 *)(st + 0x34);
		mcopy(c + 0x38, st + 0x38, 0x10);	/* owner, type, flags, fssubtype */
		mcopy(c + 0x48, st + 0x48, 0x10);	/* fstypename */
		*(u32 *)(c + 0x58) = mkstring(U, mnton);
		*(u32 *)(c + 0x5c) = mkstring(U, (const char *)st + 0x458);
		blk = (*(const u32 *)st >> 9) * *(const u32 *)(st + 8);
		if (blk < 0xfffe0002u) {
			u32 q = blk, k = 0x200;

			if (blk > 0xffff) { u32 d = 2, v; do { v = d; q = blk / v; d = v + 1; } while (q > 0xffff); k = v << 9; }
			*(u32 *)(c + 0x60) = k; *(u16 *)(c + 0x64) = (u16)q;
		}
		*(u32 *)(c + 0x68) = dev;
	}
	if (streq((const char *)st + 0x48, "autofs")) *(u64 *)(info + 0x108) = 0x20000000000ULL;
	else {
		pc = pathconf(probe, 0x12);		/* _PC_FILESIZEBITS */
		if (pc == -1) *(u64 *)(info + 0x108) = (*(u32 *)(info + 0x98) & 1) ? 0x20000000000ULL : ~0UL | 0x20000000000ULL;
		else if (pc < 0x41) *(u64 *)(info + 0x108) = pc > 0x1f ? (~0UL >> ((0x41 - pc) & 0x3f)) : 0x7fffffffUL;
		else *(u64 *)(info + 0x108) = 0x7fffffffffffffffUL;
		pc = pathconf(probe, 4);		/* _PC_NAME_MAX */
		*(u32 *)(info + 0xd4) = pc == -1 ? 0xff : (u32)(pc / 3);
	}
	if (!(st[0x41] & 0x10)) *(u32 *)(info + 0xc8) = 0x6e74776bu;	/* 'ntwk': a mount that is not local */
	if (st[0x40] & 0x80) flags |= 0x8000u;
	*(u32 *)(info + 0xc4) = flags;
}

/* ---- lookups in the trees and the volume list ------------------------------------------------------------------------------------------------------------------- */
/* the value stored for key, 0 when there is none (no node is made) */
static u32 tree_find(struct univ *U, u32 *t, u32 key)
{
	u32 d = t[0] & 7, top = t[d + 1], lev, cnt;
	int bits;
	u8 *node;

	if (d) { if ((key >> ((0x20 - 4 * d) & 0x1f)) != 0) return (0); lev = d; } else lev = 0;
	node = univ_addr(U, top & 0x7fffffffu);
	if (!node || !(top & 0x80000000u)) return (0);
	bits = (int)lev * -4 + 0x1c; cnt = 8 - lev;
	for (;;) {
		u32 ref = *(u32 *)(node + (u64)((key >> (bits & 0x1f)) & 0xf) * 4);

		if (--cnt == 0) return (ref);
		if (!ref || (int)ref >= 0) return (0);
		node = univ_addr(U, ref & 0x7fffffffu);
		if (!node) return (0);
		bits -= 4;
	}
}
static u8 *vol_by_ref(struct univ *U, u32 ref) { return (ref ? univ_addr(U, ref) : 0); }
static u8 *vol_first(struct univ *U) { u8 *r = fit_root(U); return (r ? vol_by_ref(U, *(u32 *)(r + 0x48)) : 0); }
static u8 *vol_next(struct univ *U, u8 *rec) { return (vol_by_ref(U, *(u32 *)(rec + 0xc))); }
static const char *vol_str(struct univ *U, u32 ref) { return (ref ? (const char *)univ_addr(U, ref) : ""); }
static u8 *vol_by_dev(struct univ *U, u32 dev, u32 *refp)
{
	u8 *r = fit_root(U);
	u32 ref = r ? tree_find(U, (u32 *)(r + 0x24), dev) : 0;
	u8 *rec = vol_by_ref(U, ref);

	if (rec && *(u32 *)(rec + 0x88) == dev) { if (refp) *refp = ref; return (rec); }
	return (0);
}
static u8 *vol_by_mount(struct univ *U, const char *path, u32 *refp)
{
	u8 *rec;
	u8 *r = fit_root(U);
	u32 ref;

	if (!r) return (0);
	for (ref = *(u32 *)(r + 0x48); ref; ref = *(u32 *)(rec + 0xc)) {
		rec = vol_by_ref(U, ref);
		if (!rec) break;
		if (streq(vol_str(U, *(u32 *)(rec + 0xb0)), path)) { if (refp) *refp = ref; return (rec); }
	}
	return (0);
}
static u8 *vol_by_vref(struct univ *U, int vref)	/* _FileIDTree_FindVolumeRecord: the tree of the root entry holds the volume reference numbers (key = -vref) */
{
	u8 *r = fit_root(U);
	u32 ref = r ? tree_find(U, (u32 *)r, (u32)-vref) : 0;
	u8 *rec = vol_by_ref(U, ref);

	return ((rec && *(int *)(rec + 0x4c) == -vref) ? rec : 0);
}
/* _FSNode_SetVolumeRefNumInternal */
static int vref_set(struct univ *U, int vref, u8 *rec, u32 ref)
{
	u8 *r = fit_root(U);

	if (*(u32 *)(rec + 0x4c) == 0) {
		u32 *s = tree_slot(U, (u32 *)r, (u32)-vref);

		if (!s) return (-35);
		*s = ref;
		*(int *)(rec + 0x4c) = -vref;
	} else if ((short)(vref + (short)*(int *)(rec + 0x4c)) != 0) return (-36);
	return (0);
}
/* _FileIDTreeGetVRefNumForVolumeRecordInternal: the volume reference number, given on first use (-100 for "/", the next free one else) */
static int vref_of(struct univ *U, u8 *rec, u32 ref, short *out_vref)
{
	if (*(u32 *)(rec + 0x4c) == 0) {
		const char *mp = vol_str(U, *(u32 *)(rec + 0xb0));

		if (mp[0] == '/' && mp[1] == 0) {
			if (vref_set(U, -100, rec, ref) != 0 || !*(u32 *)(rec + 0x4c)) return (-35);
		} else {
			u8 *r = fit_root(U);
			u32 v5 = *(u32 *)(r + 0x50) + 1, v6 = ~*(u32 *)(r + 0x50);

			while (vol_by_vref(U, (short)v6)) { v5++; if (v5 > 0x8000) v5 = 100; v6 = -v5; }
			if (vref_set(U, (short)v6, rec, ref) != 0 || !*(u32 *)(rec + 0x4c)) return (-35);
			*(u32 *)(r + 0x50) = v5;
		}
	}
	if (out_vref) *out_vref = (short)-*(short *)(rec + 0x4c);
	return (0);
}

/* _FSNode_VolumeMounted: a new volume record, from a statfs (the system universe) or copied from a record of the system universe (a user universe) */
static void copy_string(struct univ *D, struct univ *S, u32 *dst, u32 sref) { *dst = sref ? mkstring(D, (const char *)univ_addr(S, sref)) : 0; }

static u32 volume_add(struct univ *U, u8 *st, struct univ *S, u8 *src)
{
	u8 *r = fit_root(U), *rec;
	u32 ref = 0, *s, last, dev;

	if (!r) return (0);
	rec = univ_alloc(U, 0x15c, &ref);
	if (!rec || !ref) return (0);
	mzero(rec, 0x15c);
	*(u64 *)(rec + 0x10) = 0x0000000000800002ULL;
	*(u64 *)(rec + 0x18) = 0x0000000100000000ULL;
	if (st) {
		dev = *(const u32 *)(st + 0x30);
		fill_info(U, rec + 0x4c, st);
	} else {		/* _FSNode_CopyFSSharedDeviceInfo */
		u8 *d = rec + 0x4c, *sv = src + 0x4c;

		mcopy(d, sv, 0x110);
		*(u32 *)(d + 0x78) = 2;
		copy_string(U, S, (u32 *)(d + 0x64), *(u32 *)(sv + 0x64));
		copy_string(U, S, (u32 *)(d + 0x68), *(u32 *)(sv + 0x68));
		*(u32 *)(d + 0xc4) &= 0xefffffffu;
		copy_string(U, S, (u32 *)(d + 0xcc), *(u32 *)(sv + 0xcc));
		*(u32 *)(d + 0xec) = 0;
		copy_string(U, S, (u32 *)(d + 0xf0), *(u32 *)(sv + 0xf0));
		copy_string(U, S, (u32 *)(d + 0xf4), *(u32 *)(sv + 0xf4));
		*(u32 *)d = 0;
		dev = *(u32 *)(src + 0x88);
		if (*(u32 *)(src + 0x4c)) {		/* the system record has its volume reference number: the user's record gets the same one */
			s = tree_slot(U, (u32 *)r, *(u32 *)(src + 0x4c));
			if (!s) return (0);
			*s = ref;
			*(u32 *)(rec + 0x4c) = *(u32 *)(src + 0x4c);
		}
	}
	if (!tree_init(U, (u32 *)(rec + 0x28))) return (0);
	s = tree_slot(U, (u32 *)(rec + 0x28), 1);
	if (!s) return (0);
	*s = ref;
	if (dev) {
		s = tree_slot(U, (u32 *)(r + 0x24), dev);
		if (!s) return (0);
		*s = ref;
	}
	last = *(u32 *)(r + 0x4c);
	if (!last) *(u32 *)(r + 0x48) = ref;
	else { *(u32 *)(rec + 8) = last; *(u32 *)(univ_addr(U, last) + 0xc) = ref; }
	*(u32 *)(r + 0x4c) = ref;
	return (ref);
}

static void universe_sync(struct univ *U)
{
	static u8 sf[SF_SIZE * 32];
	int n = getfsstat(sf, (int)sizeof sf, MNT_NOWAIT), i, j;

	if (n < 1) return;
	for (i = 0; i < n; i++) {
		u8 *st = sf + (u64)i * SF_SIZE;
		int dup = 0;

		if (logon) { out("csd: mount "); out((const char *)st + 0x58); out(" type "); out((const char *)st + 0x48); out(" from "); out((const char *)st + 0x458); out("\n"); }
		if (!st[0x58] || skip_fs(st)) continue;
		if (vol_by_mount(U, (const char *)st + 0x58, 0)) continue;
		if (paired_boot() && streq((const char *)st + 0x58, DATA_MOUNT)) continue;
		for (j = i + 1; j < n; j++) if (streq((const char *)st + 0x58, (const char *)sf + (u64)j * SF_SIZE + 0x58)) dup = 1;	/* the later mount of a mount point wins */
		if (dup) continue;
		volume_add(U, st, 0, 0);
	}
}

/* ---- clients: __SCShareUniverse, __SCMapSharedSegment, the 10052 / 10054 / 10053 requests -------------------------------------------------------------------------- */
struct conn { int used; u32 pid, uid, task, flags; struct univ *U; u64 *per; u32 per_ref; u8 *H; u64 Hc; };
#define NCONN 64
static struct conn conns[NCONN];
#define NUNIV 8
static struct univ univs[NUNIV];

static struct univ *univ_for_uid(u32 uid);
static void universe_copy(struct univ *U, struct univ *S)
{
	u8 *rec;

	if (!S) return;
	for (rec = vol_first(S); rec; rec = vol_next(S, rec)) volume_add(U, 0, S, rec);
}

static struct univ *univ_for_uid(u32 uid)
{
	int i;

	for (i = 0; i < NUNIV; i++) if (univs[i].used && univs[i].uid == uid) return (&univs[i]);
	for (i = 0; i < NUNIV; i++) if (!univs[i].used) {
		if (!univ_create(&univs[i], uid)) return (0);
		univs[i].used = 1;
		if (!fit_root(&univs[i])) return (0);
		if (uid == 0) universe_sync(&univs[i]);
		else universe_copy(&univs[i], univ_for_uid(0));
		return (&univs[i]);
	}
	return (0);
}

static u64 share_region(u32 task, u64 addr, u64 size, int ro)
{
	u64 sz = size, at = 0;
	u32 obj = 0;
	int prot = ro ? 1 : 3;

	if (mach_make_memory_entry_64(mach_task_self_, &sz, addr, 3, &obj, 0) != 0) return (0);
	if (mach_vm_map(task, &at, sz, 0, 1, obj, 0, 0, prot, prot, 2) != 0) at = 0;
	mach_port_deallocate(mach_task_self_, obj);
	return (at);
}

/* __SCMapSharedSegment: the client address of segment (domain, segment) of the reference goes into the client's table */
static int map_segment(struct conn *c, u32 ref)
{
	u32 d = (ref >> 29) & 3, s = (ref >> 23) & 0x3f;
	u64 a;

	if (!c->U || !c->U->t0 || !c->per) return (0x12);
	if (!(c->flags & 1)) return (0);
	if (!c->per[d * 64 + s]) {
		a = c->U->t0[d * 64 + s];
		if (a) c->per[d * 64 + s] = share_region(c->task, a, (u64)dom_bs(d) * seg_entries(s), 1);
	}
	return (0);
}

static struct conn *conn_find(u32 pid, u32 uid)
{
	int i;

	for (i = 0; i < NCONN; i++) if (conns[i].used && conns[i].pid == pid && conns[i].uid == uid) return (&conns[i]);
	return (0);
}
static void conn_free(struct conn *c) { if (c->task) mach_port_deallocate(mach_task_self_, c->task); mzero(c, sizeof *c); }

/* __SCShareUniverse with flags 3 / 7 (64-bit pointers, native byte order): the client's header page, the client's segment table, the first mappings.  Returns the client address of the header. */
static u64 share_universe(struct univ *U, u32 pid, u32 uid, u32 task, u32 flags)
{
	struct conn *c = 0;
	u64 H = 0, hc, uv;
	u32 ref = 0, d, s;
	u64 *per;
	int i;
	u64 *h;

	for (i = 0; i < NCONN; i++) if (!conns[i].used) { c = &conns[i]; break; }
	if (!c) return (0);
	if (mach_vm_allocate(mach_task_self_, &H, vm_page_size, 1) != 0 || !H) return (0);
	h = (u64 *)H;
	hc = share_region(task, H, 0x44, 0);
	if (!hc) return (0);
	per = (u64 *)univ_alloc(U, 0x800, &ref);
	if (!per) return (0);
	mzero(per, 0x800);
	mzero(c, sizeof *c);
	c->used = 1; c->pid = pid; c->uid = uid; c->task = task; c->flags = flags; c->U = U; c->per = per; c->per_ref = ref; c->H = (u8 *)H; c->Hc = hc;
	*(u32 *)(H + 0x10) = U->ref_info;
	*(u32 *)(H + 0x14) = 0;
	*(u32 *)(H + 0x28) = 0;
	*(u32 *)(H + 0x2c) = 1;
	d = (ref >> 29) & 3; s = (ref >> 23) & 0x3f;
	if (map_segment(c, ref & ~0x7fffffu) != 0) return (0);
	h[0] = per[d * 64 + s] + (u64)dom_bs(d) * (ref & 0x7fffff);			/* the client address of its own table */
	map_segment(c, U->ref_info);
	h[1] = per[((U->ref_info >> 29) & 3) * 64 + ((U->ref_info >> 23) & 0x3f)] + (u64)dom_bs((U->ref_info >> 29) & 3) * (U->ref_info & 0x7fffff);	/* the allocation table (0x4000 when its segment is not mapped) */
	map_segment(c, 0);
	h[3] = per[0];									/* segment 0 of domain 0: the session root entry */
	h[7] = 0x44;
	*(u32 *)(H + 0x40) = uid;
	(void)uv;
	return (hc);
}

static void new_connection(u32 *buf, u32 *rep, u32 pid, u32 euid)
{
	u32 token = buf[7], uid = buf[12], flags = buf[13], task = 0;
	u64 addr = 0;
	u8 ok = 0;
	struct conn *old;

	rep[0] = 0;
	if ((uid == euid || euid == 0) && token) {
		if (flags & 4) {
			if (task_identity_token_get_task_port(token, 0, &task) != 0) task = 0;
			mach_port_deallocate(mach_task_self_, token);
		} else task = token;
		if (task) {
			struct univ *U = univ_for_uid(uid);

			if ((old = conn_find(pid, uid))) conn_free(old);
			if (U && (addr = share_universe(U, pid, uid, task, flags))) ok = 1;
			else mach_port_deallocate(mach_task_self_, task);
		}
	}
	mzero(rep, 0x30 + 8);
	rep[0] = 0x12; rep[1] = 0x30; rep[2] = buf[2]; rep[5] = 10054 + 100;
	rep[7] = 1; rep[8] = 0;
	rep[9] = (u32)addr; rep[10] = (u32)(addr >> 32); rep[11] = ok;
}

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

/* the request loop on a receive right (the service port, checked in with launchd by main, or made by csd-selftest) */
int
csd_serve(u32 port)
{
	static u32 buf[2048];
	u32 rep[32], i;

	mach_port_allocate(mach_task_self_, 3, &pset);
	mach_port_insert_member(mach_task_self_, port, pset);
	if (logon) out("csd: creating the system universe\n");
	univ_for_uid(0);		/* the system universe (FileIDTreeServerInitCallbacks: the volumes are read once at the start) */
	if (logon) out("csd: ready\n");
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
		case 10053: {				/* UniverseDisconnect(uid): the connection of this process for that uid is released; flag 1 when there was one */
			struct conn *c = conn_find(pid, buf[8]);

			reply_simple(rep, buf, 0x28, 0);
			if (c) { conn_free(c); rep[9] = 1; }
			break;
		}
		case 10052: {				/* UniverseMapSharedSegment(uid, reference): maps the segment of the reference into the caller */
			struct conn *c = conn_find(pid, buf[8]);

			reply_simple(rep, buf, 0x28, 0);
			if (c && map_segment(c, buf[9]) == 0) rep[9] = 1;
			break;
		}
		case 10054: {				/* UniverseInitializeConnection(token, uid, flags) */
			if (size < 0x38) { mach_msg_destroy(buf); continue; }
			new_connection(buf, rep, pid, uid);
			mach_msg(rep, 1, rep[1], 0, 0, 0, 0);
			continue;
		}
		case 17020:				/* FileIDTree GetCurrentFModWatchEventID: the FSEvents id (ioctl on the fsevents device; 0 when it cannot be read, as Apple's) */
			reply_simple(rep, buf, 0x2c, 0); break;
		case 17022: {				/* GetBootGUID: a random UUID made at the first request, one byte per word; word 0x64 = 1 */
			static u8 bg[16]; static int bgo;
			u32 *rr = rep;

			if (!bgo) { for (i = 0; i < 16; i++) bg[i] = (u8)random(); bg[6] = (bg[6] & 0x0f) | 0x40; bg[8] = (bg[8] & 0x3f) | 0x80; bgo = 1; }
			reply_simple(rr, buf, 0x68, 0);
			for (i = 0; i < 16; i++) *((u8 *)rr + 0x24 + 4 * i) = bg[i];
			*((u8 *)rr + 0x64) = 1;
			break;
		}
		case 17024: {				/* InitService(uid): 1 when the caller has a connection for that uid and may use it (uid is its own, or it is root) */
			struct conn *c = conn_find(pid, buf[8]);

			reply_simple(rep, buf, 0x28, 0);
			if ((buf[8] == uid || uid == 0) && c && c->U) { univ_for_uid(0); *((u8 *)rep + 0x24) = 1; }
			break;
		}
		case 17025:				/* GetVRefNumForDevice(uid, device): the volume reference number (a short) and a success byte */
		case 17026: {				/* GetVRefNumForMountPath(uid, path) */
			struct conn *c = conn_find(pid, buf[8]);
			struct univ *S = univ_for_uid(0);
			const char *path = (const char *)(buf + 11);
			u32 dev = buf[9], ref = 0;
			short vref = 0;
			int ok = 0;

			reply_simple(rep, buf, 0x2c, 0);
			if (id == 17026 && (size < 0x2c || buf[10] > 0x400)) { mach_msg_destroy(buf); continue; }
			if (c && c->U && S) {
				u8 *rec = id == 17025 ? vol_by_dev(S, dev, &ref) : vol_by_mount(S, path, &ref);

				if (!rec) { universe_sync(S); rec = id == 17025 ? vol_by_dev(S, dev, &ref) : vol_by_mount(S, path, &ref); }
				if (rec && vref_of(S, rec, ref, &vref) == 0) {
					ok = 1;
					if (c->U != S) {
						u32 uref = 0;
						u8 *urec = vol_by_dev(c->U, *(u32 *)(rec + 0x88), &uref);

						if (!urec) { uref = volume_add(c->U, 0, S, rec); urec = uref ? univ_addr(c->U, uref) : 0; }
						ok = urec && vref_set(c->U, vref, urec, uref) == 0;
					}
				}
			}
			*(u16 *)((u8 *)rep + 0x24) = (u16)vref;
			*((u8 *)rep + 0x28) = (u8)ok;
			break;
		}
		default:				/* no reply, as Apple's (the kernel sends the caller a send-once notification, id 71, when the right is destroyed) */
			mach_msg_destroy(buf); continue;
		}
		mach_msg(rep, 1, rep[1], 0, 0, 0, 0);
	}
}

#ifndef CSD_LIB
int
main(int argc, char **argv)
{
	u32 port = 0;
	const char *name = argc > 1 ? argv[1] : "com.apple.CoreServices.coreservicesd";
	int kr;

	logon = getenv("CSD_LOG") != 0;
	kr = bootstrap_check_in(bootstrap_port, name, &port);
	if (kr != 0) { out("coreservicesd: check-in failed "); hex((u32)kr, 8); out("\n"); return (1); }
	return (csd_serve(port));
}
#else
void csd_set_log(int on) { logon = on; }
#endif
