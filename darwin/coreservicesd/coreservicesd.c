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
extern int mach_vm_deallocate(u32 task, u64 addr, u64 size);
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
static struct univ *g_sys;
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
extern int open(const char *path, int flags, ...);
extern int ioctl(int fd, unsigned long req, ...);
static int fse_fd = -2;
static u64 fsevents_id(void)	/* the event id of /dev/fsevents (FSEVENTS_GET_CURRENT_ID), 0 when the device is not there */
{
	u64 id = 0;

	if (fse_fd == -2) fse_fd = open("/dev/fsevents", 0);
	if (fse_fd < 0 || ioctl(fse_fd, 0x40087367UL, &id) != 0) return (0);
	return (id);
}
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
	*(u64 *)(e + 0x54) = (U == g_sys || !g_sys) ? fsevents_id() : 0;	/* a user universe takes the system's at the first sync */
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

/* ---- IOKit and DiskArbitration: _FSNode_FillIOKitProperties, __GetIOKitDeviceTypeFromDeviceID, _FSNode_FillIOKitDiskImageProperties ---------------------------------------------- */
typedef const void *cfref;
extern cfref CFStringCreateWithCString(cfref alloc, const char *s, u32 enc);
extern cfref CFNumberCreate(cfref alloc, long type, const void *v);
extern cfref CFArrayCreateMutable(cfref alloc, long cap, const void *cb);
extern void CFArrayAppendValue(cfref a, cfref v);
extern cfref CFDictionaryCreate(cfref alloc, const cfref *k, const cfref *v, long n, const void *kcb, const void *vcb);
extern cfref CFPropertyListCreateData(cfref alloc, cfref plist, long format, unsigned long options, cfref *err);
extern long CFDataGetLength(cfref d);
extern const u8 *CFDataGetBytePtr(cfref d);
extern const char kCFTypeArrayCallBacks, kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks;
extern cfref CFDictionaryGetValue(cfref d, cfref k);
extern void CFDictionarySetValue(cfref d, cfref k, cfref v);
extern long CFStringCompare(cfref a, cfref b, u64 opts);
extern u8 CFStringGetCString(cfref s, char *buf, long size, u32 enc);
extern void CFRelease(cfref r);
extern cfref CFLocaleGetSystem(void);
extern cfref CFLocaleGetIdentifier(cfref l);
extern int u_strToLower(u16 *d, int cap, const u16 *s, int len, const char *locale, int *err);		/* libicucore */
extern char *u_strToUTF8(char *d, int cap, int *len, const u16 *s, int slen, int *err);
extern int UCCompareTextNoLocale(u32 options, const u16 *a, unsigned long na, const u16 *b, unsigned long nb, u8 *equivalent, int *order);	/* CarbonCore */
extern u8 CFBooleanGetValue(cfref b);
extern u64 CFGetTypeID(cfref r);
extern u64 CFBooleanGetTypeID(void);
extern u64 CFNumberGetTypeID(void);
extern u64 CFStringGetTypeID(void);
extern u64 CFDataGetTypeID(void);
extern cfref CFStringCreateFromExternalRepresentation(cfref alloc, cfref data, u32 enc);
extern cfref CFURLCreateWithString(cfref alloc, cfref s, cfref base);
extern u8 CFURLGetFileSystemRepresentation(cfref url, u8 resolve, char *buf, long size);
extern void *IOBSDNameMatching(u32 master, u32 options, const char *name);
extern u32 IOServiceGetMatchingService(u32 master, void *matching);
extern int IOObjectRelease(u32 o);
extern u32 IOObjectConformsTo(u32 o, const char *cls);
extern cfref IORegistryEntrySearchCFProperty(u32 e, const char *plane, cfref key, cfref alloc, u32 opts);
extern cfref IORegistryEntryCreateCFProperty(u32 e, cfref key, cfref alloc, u32 opts);
extern int IORegistryEntryGetParentEntry(u32 e, const char *plane, u32 *parent);
extern int IORegistryEntryGetParentIterator(u32 e, const char *plane, u32 *it);
extern int IORegistryEntryCreateIterator(u32 e, const char *plane, u32 opts, u32 *it);
extern u32 IOIteratorNext(u32 it);
extern u32 IOIteratorIsValid(u32 it);
extern void IOIteratorReset(u32 it);
extern cfref DASessionCreate(cfref alloc);
extern cfref DADiskCreateFromBSDName(cfref alloc, cfref session, const char *name);
extern cfref DADiskCopyDescription(cfref disk);
extern cfref kDADiskDescriptionMediaEncryptedKey;
#define UTF8 0x08000100u
static cfref K(const char *s) { return (CFStringCreateWithCString(0, s, UTF8)); }

static u32 io_object(const char *bsd, const char *cls)	/* _FSNode_identifierToIOKitObject: the IOMedia of the BSD name, or its parent that conforms to cls */
{
	void *m = IOBSDNameMatching(0, 0, bsd);
	u32 o, par = 0;
	cfref a, b;

	if (!m) return (0);
	a = K("IOProviderClass"); b = K("IOMedia");
	CFDictionarySetValue(m, a, b); CFRelease(a); CFRelease(b);
	o = IOServiceGetMatchingService(0, m);
	if (!cls || !o) return (o);
	if (IORegistryEntryGetParentEntry(o, "IOService", &par) != 0) { IOObjectRelease(o); return (0); }
	for (;;) {
		if (IOObjectConformsTo(par, cls)) { IOObjectRelease(o); return (par); }
		IOObjectRelease(o); o = par;
		if (IORegistryEntryGetParentEntry(o, "IOService", &par) != 0) { IOObjectRelease(o); return (0); }
	}
}
static u32 io_parent_of_class(u32 obj, const char *cls)	/* _FSNode_IOKitObjectFindParentOfClass */
{
	u32 it = 0, e, found = 0;

	if (IORegistryEntryCreateIterator(obj, "IOService", 3, &it) != 0) return (0);
	if (!IOIteratorIsValid(it)) IOIteratorReset(it);
	while ((e = IOIteratorNext(it)) != 0) { if (IOObjectConformsTo(e, cls)) { found = e; break; } IOObjectRelease(e); }
	if (it) IOObjectRelease(it);
	return (found);
}
static int cf_is_string(cfref v) { return (CFGetTypeID(v) == CFStringGetTypeID()); }
static int cfstr_eq(cfref v, const char *s, u64 opts) { cfref k = K(s); long r = CFStringCompare(v, k, opts); CFRelease(k); return (r == 0); }
static int ipod_entry(u32 e)		/* _IsDeviceiPodFromEntry (as Apple's: the vendor test compares the product string again) */
{
	u32 nub = io_parent_of_class(e, "IOSCSIPeripheralDeviceNub");
	int r = 0;

	if (nub) {
		cfref k = K("Product Identification"), p = IORegistryEntryCreateCFProperty(nub, k, 0, 0);

		CFRelease(k);
		if (p) {
			if (cf_is_string(p) && cfstr_eq(p, "iPod", 1)) {
				cfref k2 = K("Vendor Identification"), v = IORegistryEntryCreateCFProperty(nub, k2, 0, 0);

				CFRelease(k2);
				if (v) { r = cf_is_string(v) ? cfstr_eq(p, "Apple", 1) : 0; CFRelease(v); }
			}
			CFRelease(p);
		}
		IOObjectRelease(nub);
	}
	return (r);
}
static u32 io_device_type(u32 flag0, const char *bsd)		/* __GetIOKitDeviceTypeFromDeviceID: 'hdsk' for a disk, 'cddr', 'dvdr', 'rmov', 'fire', 'iPod', 'flpy', 'bd  ' */
{
	u32 o, drv, par = 0, it = 0, res = 0x6864736b;
	int cd = 0, dvd = 0;

	if (!bsd) return (0x3f3f3f3f);
	o = io_object(bsd, 0);
	for (;;) {
		if (!o) return (flag0 ? 0x63646472 : 0x6864736b);
		if (IOObjectConformsTo(o, "IOCDMedia")) cd = 1;
		if (IOObjectConformsTo(o, "IODVDMedia")) dvd = 1;
		if (IORegistryEntryGetParentIterator(o, "IOService", &it) != 0) { IOObjectRelease(o); return (flag0 ? 0x63646472 : 0x6864736b); }
		IOObjectRelease(o);
		o = IOIteratorNext(it); IOObjectRelease(it);
		if (!o) return (flag0 ? 0x63646472 : 0x6864736b);
		if (IOObjectConformsTo(o, "IOBlockStorageDriver")) break;
	}
	drv = o;
	if (!flag0) {
		u32 n = drv;

		for (;;) {
			int hit = IOObjectConformsTo(n, "IOATADevice") || IOObjectConformsTo(n, "IOATAPIDevice") || IOObjectConformsTo(n, "IOSCSIDevice");

			if (!hit && IOObjectConformsTo(n, "IOUSBDevice")) { res = 0x726d6f76; hit = 1; }
			else if (!hit && IOObjectConformsTo(n, "IOFireWireDevice")) { res = 0x66697265; hit = 1; }
			if (hit) { if (n != drv) IOObjectRelease(n); break; }
			if (IORegistryEntryGetParentEntry(n, "IOService", &par) != 0) { res = 0x3f3f3f3f; if (n != drv) IOObjectRelease(n); break; }
			if (n != drv) IOObjectRelease(n);
			n = par;
			if (!n) { res = 0x3f3f3f3f; break; }
		}
		IOObjectRelease(drv);
		if (res != 0x3f3f3f3f) return (res);
		return (0x6864736b);
	}
	{
		u32 r5, r7;
		int sel;

		if (IOObjectConformsTo(drv, "IOBDBlockStorageDriver")) { sel = !(dvd ? 0 : 1); r5 = 0x63646472; r7 = 0x62642020; (void)sel; res = dvd ? 0x64766420 : 0x62642020; }
		else if (IOObjectConformsTo(drv, "IODVDBlockStorageDriver")) { res = cd ? 0x63646472 : 0x64766420; }
		else if (IOObjectConformsTo(drv, "IOCDBlockStorageDriver")) res = 0x63646472;
		else if (IOObjectConformsTo(drv, "IOMOBlockStorageDriver")) res = 0x726d6f76;
		else res = ipod_entry(drv) ? 0x69506f64 : 0x666c7079;
		(void)r5; (void)r7;
		IOObjectRelease(drv);
		return (res);
	}
}
/* flags: the info flags word (byte 0: 4/8/0xc internal/external, 3/2 ejectable/removable, 0x20 disk image); returns 1 when the IOMedia was found */
static int fill_iokit(struct univ *U, const char *bsd, u32 *flags, u8 *info)
{
	u32 o = io_object(bsd, 0), nub;
	cfref k, d, v;
	char buf[1024];

	if (!o) return (0);
	k = K("Protocol Characteristics"); d = IORegistryEntrySearchCFProperty(o, "IOService", k, 0, 3); CFRelease(k);
	if (d) {
		cfref lk = K("Physical Interconnect Location");

		v = CFDictionaryGetValue(d, lk); CFRelease(lk);
		if (v) { if (cfstr_eq(v, "Internal/External", 0)) *flags |= 0xc; else if (cfstr_eq(v, "Internal", 0)) *flags |= 4; else if (cfstr_eq(v, "External", 0)) *flags |= 8; }
		CFRelease(d);
	}
	k = K("IOMediaIcon"); d = IORegistryEntrySearchCFProperty(o, "IOService", k, 0, 3); CFRelease(k);
	if (d) {
		cfref k1 = K("IOBundleResourceFile"), k2 = K("CFBundleIdentifier"), a = CFDictionaryGetValue(d, k1), b = CFDictionaryGetValue(d, k2);

		if (a && b) {
			if (CFStringGetCString(a, buf, sizeof buf, UTF8)) *(u32 *)(info + 0xf0) = mkstring(U, buf);
			if (CFStringGetCString(b, buf, sizeof buf, UTF8)) *(u32 *)(info + 0xf4) = mkstring(U, buf);
		}
		CFRelease(k1); CFRelease(k2); CFRelease(d);
	}
	k = K("Ejectable"); v = IORegistryEntryCreateCFProperty(o, k, 0, 0); CFRelease(k);
	if (v) { u64 t = CFGetTypeID(v); if ((t == CFBooleanGetTypeID() || t == CFNumberGetTypeID()) && CFBooleanGetValue(v)) *flags |= 3; CFRelease(v); }
	k = K("Removable"); v = IORegistryEntryCreateCFProperty(o, k, 0, 0); CFRelease(k);
	if (v) { u64 t = CFGetTypeID(v); if ((t == CFBooleanGetTypeID() || t == CFNumberGetTypeID()) && CFBooleanGetValue(v)) *flags |= 2; CFRelease(v); }
	{	/* _FSNode_FillIOKitDiskImageProperties: a disk image (AppleDiskImageDevice: DiskImageURL, IOHDIXHDDrive: image-path) */
		u32 im = io_parent_of_class(o, "AppleDiskImageDevice");

		if (im) {
			*flags |= 0x20;
			k = K("DiskImageURL"); v = IORegistryEntryCreateCFProperty(im, k, 0, 0); CFRelease(k);
			if (v) {
				if (cf_is_string(v)) {
					cfref url = CFURLCreateWithString(0, v, 0);

					buf[0] = 0;
					if (!url || !CFURLGetFileSystemRepresentation(url, 1, buf, sizeof buf)) CFStringGetCString(v, buf, sizeof buf, UTF8);
					if (url) CFRelease(url);
					*(u32 *)(info + 0xcc) = mkstring(U, buf);
				}
				CFRelease(v);
			}
			IOObjectRelease(im);
		} else if ((im = io_parent_of_class(o, "IOHDIXHDDrive")) != 0) {
			*flags |= 0x20;
			k = K("image-path"); v = IORegistryEntryCreateCFProperty(im, k, 0, 0); CFRelease(k);
			if (v) {
				if (CFGetTypeID(v) == CFDataGetTypeID()) {
					cfref s = CFStringCreateFromExternalRepresentation(0, v, UTF8);

					if (s) { if (CFStringGetCString(s, buf, sizeof buf, UTF8)) *(u32 *)(info + 0xcc) = mkstring(U, buf); CFRelease(s); }
				}
				CFRelease(v);
			}
			IOObjectRelease(im);
		}
	}
	nub = io_object(bsd, "IOSCSIPeripheralDeviceNub");
	if (nub) {
		cfref pk = K("Product Identification"), p = IORegistryEntryCreateCFProperty(nub, pk, 0, 0);

		CFRelease(pk);
		if (p) {
			if (cf_is_string(p) && cfstr_eq(p, "iPod", 1)) {
				cfref vk = K("Vendor Identification"), vv = IORegistryEntryCreateCFProperty(nub, vk, 0, 0);

				CFRelease(vk);
				if (vv) { if (cf_is_string(vv) && cfstr_eq(p, "Apple", 1)) *flags |= 0x100; CFRelease(vv); }
			}
			CFRelease(p);
		}
		IOObjectRelease(nub);
	}
	*(u32 *)(info + 0xc8) = io_device_type(*flags & 1, bsd);
	IOObjectRelease(o);
	return (1);
}
static int disk_encrypted(const char *mntfrom)
{
	cfref sess = DASessionCreate(0), disk, desc, v;
	int r = 0;

	if (!sess) return (0);
	disk = DADiskCreateFromBSDName(0, sess, mntfrom);
	if (disk) {
		desc = DADiskCopyDescription(disk);
		if (desc) { v = CFDictionaryGetValue(desc, kDADiskDescriptionMediaEncryptedKey); if (v) r = CFBooleanGetValue(v) != 0; CFRelease(desc); }
		CFRelease(disk);
	}
	CFRelease(sess);
	return (r);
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
		/* the record keeps the flags of "/" (read-only, snapshot): the Mac's record has 0x4480d001, measured on the Mac VM and on the lab VM (research CORESERVICESD-WIRE.md) */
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
	else {
		const char *from = (const char *)st + 0x458;
		const char *bsd = 0;

		if (streq((const char *)st + 0x48, "lifs")) bsd = 0;		/* "lifs": the name has host:/path form, not handled */
		else if (!(from[0] == '/' && from[1] == 'd' && from[2] == 'e' && from[3] == 'v' && from[4] == '/')) bsd = 0;
		else { const char *q = from + 4; bsd = q + 1; }
		if (bsd) fill_iokit(U, bsd, &flags, info);
		if (disk_encrypted(from)) flags |= 0x4000u;
	}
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

extern int gettimeofday(void *tv, void *tz);
static long now_secs(void) { long tv[2] = { 0, 0 }; gettimeofday(tv, 0); return (tv[0]); }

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


/* ---- node entries: names under a volume (_FSNodeEntry_AddChild, _FSNodeEntry_FindChildByName, _FileIDTree_GetChildIDFromNameInternal, _FSNodeEntry_GetByRelativePath) ---------- */
/* A node entry is 0x28 bytes (the volume record itself is the entry of node 1): [0] hash | length, [1] reference of the name (not terminated), [2] previous and [3] next entry of the same
   directory (sorted by [0]), [4] flags (type in the low bits, 0x10000000 ASCII hash, 0x40000000 case-sensitive), [5] reference of the volume record, [6] reference of the first child
   (or of a node of the children tree), [7] file id.  The children of a directory are a chain sorted by [0]; Apple splits a chain of more than 16 entries into a tree by the top
   nibbles of the hash (_InsertEntryInChildrenTree, below). */
/* UTF-8 to UTF-16 as _CalculateHashValue and _CompareNames convert names: an ill-formed sequence becomes "?" and ends the name, at most 255 units */
static u32 utf8_units(const u8 *s, u32 len, u16 *d)
{
	u32 i = 0, n = 0;

	while (i < len && n <= 0xfe) {
		u32 c = s[i++], need, min, k;

		if (c < 0x80) { d[n++] = (u16)c; continue; }
		if (c >= 0xc2 && c <= 0xdf) { need = 1; min = 0x80; c &= 0x1f; }
		else if (c >= 0xe0 && c <= 0xef) { need = 2; min = 0x800; c &= 0x0f; }
		else if (c >= 0xf0 && c <= 0xf4) { need = 3; min = 0x10000; c &= 0x07; }
		else { d[n++] = '?'; break; }
		for (k = 0; k < need && i < len && (s[i] & 0xc0) == 0x80; k++) c = (c << 6) | (s[i++] & 0x3f);
		if (k < need || c < min || (c >= 0xd800 && c <= 0xdfff) || c > 0x10ffff) { d[n++] = '?'; break; }
		if (c < 0x10000) { d[n++] = (u16)c; continue; }
		if (n >= 0xfe) { d[n++] = '?'; break; }
		c -= 0x10000; d[n++] = (u16)(0xd800 + (c >> 10)); d[n++] = (u16)(0xdc00 + (c & 0x3ff));
	}
	return (n);
}
/* _CalculateHashValue: ASCII names are lower-cased by a table; a name with any other byte is lower-cased by ICU (u_strToLower, the identifier of the system locale) and hashed over as many bytes as the original has */
static u32 name_hash(const u8 *s, u32 len, int cs, u32 *flagsout)
{
	static u8 low[1536];
	const u8 *p = s;
	u32 h = len, i, fl = 0x10000000u;

	if (!cs) {
		mzero(low, sizeof low);
		if (len > sizeof low) len = sizeof low;
		for (i = 0; i < len; i++) { u8 c = s[i]; if (c >= 0x80 || !c) break; low[i] = (c >= 'A' && c <= 'Z') ? c + 32 : c; }
		if (i < len) {
			static u16 w[256], lw[512];
			char loc[0x9d];
			cfref l = CFLocaleGetSystem(), id = l ? CFLocaleGetIdentifier(l) : 0;
			int err = 0, n;

			loc[0] = 0;
			if (id && !CFStringGetCString(id, loc, sizeof loc, UTF8)) loc[0] = 0;
			fl = 0;
			n = u_strToLower(lw, 512, w, (int)utf8_units(s, len, w), loc, &err);
			err = 0;
			u_strToUTF8((char *)low, sizeof low, 0, lw, n, &err);
		}
		p = low;
		len = h;
	}
	if (len < 0x61) {
		u32 n4 = len & ~3u;
		for (i = 0; i < n4; i += 4) h = p[i + 3] + (u32)p[i + 2] * 0x101 + (u32)p[i + 1] * 0x10201 + (u32)p[i] * 0x1030301 + h * 0x4060401;
		for (; i < len; i++) h = p[i] + h * 0x101;
	} else {
		u32 off, k, base[3];

		base[0] = 0; base[1] = (len >> 1) - 16; base[2] = len - 32;
		for (k = 0; k < 3; k++) for (off = 0; off < 32; off += 4) {
			const u8 *q = p + base[k] + off;
			h = q[3] + (u32)q[2] * 0x101 + (u32)q[1] * 0x10201 + (u32)q[0] * 0x1030301 + h * 0x4060401;
		}
	}
	if (cs) fl += 0x40000000u;
	if (flagsout) *flagsout = fl;
	return ((h & 0xfffffc00u) | len);
}
static int ci_equal(const u8 *a, u32 la, const u8 *b, u32 lb)
{
	u32 i;

	if (la != lb) return (0);
	for (i = 0; i < la; i++) {
		u8 x = a[i], y = b[i];
		if (x >= 'A' && x <= 'Z') x += 32;
		if (y >= 'A' && y <= 'Z') y += 32;
		if (x != y) return (0);
	}
	return (1);
}
static int names_equal(const u8 *a, u32 la, const u8 *b, u32 lb, u32 flags)
{
	u32 i;

	if (flags & 0x40000000u) { if (la != lb) return (0); for (i = 0; i < la; i++) if (a[i] != b[i]) return (0); return (1); }
	if (flags & 0x10000000u) return (ci_equal(a, la, b, lb));	/* _CompareNames: ASCII entries with strncasecmp */
	{							/* the others with UCCompareTextNoLocale, kUCCollateTypeHFSExtFormat, case-insensitive */
		static u16 x[256], y[256];
		u32 nx = utf8_units(a, la, x), ny = utf8_units(b, lb, y);
		u8 same = 0;

		return (UCCompareTextNoLocale(0x1000008, x, nx, y, ny, &same, 0) == 0 && same);
	}
}
static int vol_case_sensitive(const u8 *vrec) { return ((*(const u32 *)(vrec + 0xe4) >> 11) & 1); }

static u8 *node_by_id(struct univ *U, u8 *vrec, u32 id, u32 *refp)
{
	u32 ref;

	if (id == *(u32 *)(vrec + 0x1c)) { if (refp) *refp = 0; return (vrec); }
	ref = tree_find(U, (u32 *)(vrec + 0x28), id);
	if (refp) *refp = ref;
	return (ref ? univ_addr(U, ref) : 0);
}
/* The children of a directory are one chain sorted by hash.  A first-child word (the slot) is the first entry, or with bit 31 a node of 16 slots indexed by the next nibble
 * of the hash (_InsertEntryInChildrenTree); the slot of a node is the first entry of the chain with that prefix, or a further node.  At most 8 levels. */
static u32 *slot_of(struct univ *U, u8 *parent, u32 hash, u32 *depth)
{
	u32 *slot = (u32 *)(parent + 0x18), d = 0;

	while ((int)*slot < 0 && d < 8) {
		u32 *n = (u32 *)univ_addr(U, *slot & 0x7fffffffu);

		if (!n) break;
		slot = &n[(hash >> (28 - 4 * d)) & 0xf];
		d++;
	}
	if (depth) *depth = d;
	return (slot);
}
/* the first entry of the chain below a slot */
static u32 first_entry(struct univ *U, u32 ref, int depth)
{
	u32 i, r, *n;

	if ((int)ref >= 0) return (ref);
	n = depth < 8 ? (u32 *)univ_addr(U, ref & 0x7fffffffu) : 0;
	for (i = 0; n && i < 16; i++) if (n[i] && (r = first_entry(U, n[i], depth + 1)) != 0) return (r);
	return (0);
}
static u32 first_child(struct univ *U, u8 *dir) { return (first_entry(U, *(u32 *)(dir + 0x18), 0)); }
static u8 *find_child(struct univ *U, u8 *parent, const u8 *name, u32 len, u32 hash, u32 flags)
{
	u32 ref = *slot_of(U, parent, hash, 0);

	while (ref && (int)ref >= 0) {
		u32 *e = (u32 *)univ_addr(U, ref);
		const u8 *en;

		if (!e || hash < e[0]) break;
		if (e[0] == hash && (((e[4] ^ flags) >> 28) & 1) == 0 && (en = (const u8 *)univ_addr(U, e[1])) != 0 && names_equal(en, e[0] & 0x3ff, name, len, flags))
			return ((u8 *)e);
		ref = e[3];
	}
	return (0);
}
/* links the entry into the chain after the entries with a smaller or equal hash, and splits a slot that now has more than 16 entries with its prefix
 * (at the top level the shift of Apple's 32-bit code is 32, which is 0: only equal hashes count there) */
static void child_insert(struct univ *U, u8 *parent, u32 eref)
{
	u32 *e = (u32 *)univ_addr(U, eref), hash = e[0], depth = 0, *slot = slot_of(U, parent, hash, &depth);
	u32 prev = 0, next = *slot ? *slot : first_child(U, parent), first[16], n = 0, i, ref;

	if (*slot) prev = *(u32 *)(univ_addr(U, next) + 8);
	while (next) {
		u32 *x = (u32 *)univ_addr(U, next);

		if (!x || hash < x[0]) break;
		prev = next;
		next = x[3];
	}
	e[2] = prev; e[3] = next;
	if (prev) *(u32 *)(univ_addr(U, prev) + 0xc) = eref;
	if (next) *(u32 *)(univ_addr(U, next) + 8) = eref;
	if (!*slot || *slot == next) *slot = eref;
	if (depth > 7) return;
	for (i = 0; i < 16; i++) first[i] = 0;
	for (ref = *slot; ref; ) {
		u32 *x = (u32 *)univ_addr(U, ref);

		if (!x || (x[0] ^ hash) >> (depth ? 32 - 4 * depth : 0)) break;
		n++;
		i = (x[0] >> (28 - 4 * depth)) & 0xf;
		if (!first[i]) first[i] = ref;
		ref = x[3];
	}
	if (n > 16) {
		u32 nref = 0, *node = (u32 *)univ_alloc(U, 0x40, &nref);

		if (!node) return;
		mcopy(node, first, sizeof first);
		*slot = nref | 0x80000000u;
	}
}
static void node_unlink(struct univ *U, u8 *parent, u8 *node)
{
	u32 prev = *(u32 *)(node + 8), next = *(u32 *)(node + 0xc), *slot = slot_of(U, parent, *(u32 *)node, 0);

	if (*slot && univ_addr(U, *slot) == node) *slot = next && slot_of(U, parent, *(u32 *)univ_addr(U, next), 0) == slot ? next : 0;
	if (prev) *(u32 *)(univ_addr(U, prev) + 0xc) = next;
	if (next) *(u32 *)(univ_addr(U, next) + 8) = prev;
}
/* the file id of a new entry: the system universe counts (+0xc4 of the volume record, from 2; 0x10 at least below the root), a user universe asks the system universe (_SystemFileIDAllocator) */
static u8 *child_get(struct univ *U, u8 *vrec, u32 vref, u8 *parent, const u8 *name, u32 len, u32 opts, u32 hflags, int create, u32 *idout);
static u8 *add_child(struct univ *U, u8 *vrec, u32 vref, u8 *parent, const u8 *name, u32 len, u32 hash, u32 flags, u32 opts, u32 hflags)
{
	u32 eref = 0, id, *slot;
	u32 *e = (u32 *)univ_alloc(U, 0x28, &eref), *w[1];
	u8 *nm;
	u32 nref = 0;

	(void)w;
	if (!e) return (0);
	nm = univ_alloc(U, len, &nref);
	if (!nm) return (0);
	mcopy(nm, name, len);
	mzero(e, 0x28);
	e[0] = hash; e[1] = nref; e[4] = flags; e[5] = vref;
	if (U == g_sys || !g_sys) {
		u32 *cnt = (u32 *)(vrec + 0xc4);

		if (*(u32 *)((u8 *)parent + 0x1c) != 1 && *cnt < 0x10) *cnt = 0x10;
		for (;;) { id = *cnt; slot = tree_slot(U, (u32 *)(vrec + 0x28), id); if (!slot) return (0); if (*slot == 0) break; (*cnt)++; }
		*cnt = id + 1;
	} else {			/* the system universe has the entry first; its id is ours */
		u32 sref = 0;
		u8 *svrec = vol_by_dev(g_sys, *(u32 *)(vrec + 0x88), &sref), *sparent, *sc;
		u32 sid = 0;

		if (!svrec) return (0);
		sparent = node_by_id(g_sys, svrec, *(u32 *)((u8 *)parent + 0x1c), 0);
		if (!sparent) return (0);
		sc = child_get(g_sys, svrec, sref, sparent, name, len, opts, hflags, 1, &sid);
		if (!sc) return (0);
		id = sid;
		slot = tree_slot(U, (u32 *)(vrec + 0x28), id);
		if (!slot) return (0);
	}
	e[7] = id;
	*slot = eref;
	child_insert(U, parent, eref);
	return ((u8 *)e);
}
/* _FileIDTree_GetChildIDFromNameInternal / one step of _FSNodeEntry_GetByRelativePath */
static u8 *child_get(struct univ *U, u8 *vrec, u32 vref, u8 *parent, const u8 *name, u32 len, u32 opts, u32 hflags, int create, u32 *idout)
{
	u32 hf = 0, hash = name_hash(name, len, vol_case_sensitive(vrec), &hf), flags = opts | (hflags ? hf : 0);
	u8 *c = find_child(U, parent, name, len, hash, flags);

	if (!c && create) c = add_child(U, vrec, vref, parent, name, len, hash, flags, opts, hflags);
	if (c && idout) *idout = *(u32 *)(c + 0x1c);
	return (c);
}
/* _FileIDTree_GetFileIDFromPathInternal: walk (and make) the entries of a relative path below node `parentid` */
static int path_get(struct univ *U, int vref, u32 parentid, const char *path, u32 opts, u32 *idout)
{
	u8 *r = fit_root(U), *vrec, *cur;
	u32 vr = r ? tree_find(U, (u32 *)r, (u32)-vref) : 0, cid;
	const char *p = path;

	vrec = vr ? univ_addr(U, vr) : 0;
	if (!vrec || *(int *)(vrec + 0x4c) != -vref) return (-35);
	cur = node_by_id(U, vrec, parentid, 0);
	if (!cur) return (-43);
	if (*p == '/') return (-36);
	cid = *(u32 *)(cur + 0x1c);
	while (*p) {
		u32 len = 0;
		const char *q;
		int last;

		while (p[len] && p[len] != '/') len++;
		if (!len) { p++; continue; }
		q = p + len;
		while (*q == '/') q++;
		last = (*q == 0);
		cur = child_get(U, vrec, vr, cur, (const u8 *)p, len, last ? (opts & 7) : 2, 1, 1, &cid);
		if (!cur) return (-36);
		p = q;
	}
	*idout = cid;
	return (0);
}

/* _FileIDTreeSetVolumeNameInternal for a volume that has no root child yet: the name string (+0x54) and the entry of the volume's root directory under node 1 (its id must be 2) */
static int vcb_name(struct univ *U, u8 *rec, u32 vref, int vrefnum, const char *name)
{
	u32 id = 0, len = (u32)slen(name);
	const char *cur = *(u32 *)(rec + 0x54) ? (const char *)univ_addr(U, *(u32 *)(rec + 0x54)) : 0;

	if (!cur || !streq(cur, name)) *(u32 *)(rec + 0x54) = mkstring(U, name);
	if (*(u32 *)(rec + 0x18) == 0) {
		u8 *c = child_get(U, rec, vref, rec, (const u8 *)name, len, 0, 0, 1, &id);

		(void)vrefnum;
		if (!c) return (-36);
		return (id == 2 ? 0 : -36);
	}
	return (0);
}

/* ---- clients: __SCShareUniverse, __SCMapSharedSegment, the 10052 / 10054 / 10053 requests -------------------------------------------------------------------------- */
struct conn { int used; u32 pid, uid, task, flags; struct univ *U; u64 *per; u32 per_ref; u8 *H; u64 Hc; };
#define NCONN 512		/* one per live client process (more than 64 run on a desktop) */
static struct conn conns[NCONN];
extern int kill(int pid, int sig);
extern int *__error(void);
#define NUNIV 8
static struct univ univs[NUNIV];

static struct univ *univ_for_uid(u32 uid);
static void universe_copy(struct univ *U, struct univ *S)
{
	u8 *rec;

	if (!S) return;
	{ u8 *sr = fit_root(S), *ur = fit_root(U); if (sr && ur) *(u64 *)(ur + 0x54) = *(u64 *)(sr + 0x54); }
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
		if (uid == 0) { g_sys = &univs[i]; universe_sync(&univs[i]); }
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
/* the slot keeps its header page and its segment table of the universe (univ_alloc has no free): the next client of that universe takes them over */
static void conn_free(struct conn *c) { if (c->task) mach_port_deallocate(mach_task_self_, c->task); c->used = 0; c->task = 0; c->pid = 0; }

/* A client that exits sends no 10053: without this the table fills up and every new program aborts in CarbonCore
 * (_CARBONCORE__ABORTING_BECAUSE_CORESERVICESD_RETURNED_AN_ERROR).  Apple's daemon learns it from the death of the task port. */
static void conns_reap(void)
{
	int i;

	for (i = 0; i < NCONN; i++) if (conns[i].used && kill((int)conns[i].pid, 0) != 0 && *__error() == 3 /* ESRCH */) conn_free(&conns[i]);
}

/* __SCShareUniverse with flags 3 / 7 (64-bit pointers, native byte order): the client's header page, the client's segment table, the first mappings.  Returns the client address of the header. */
static u64 share_universe(struct univ *U, u32 pid, u32 uid, u32 task, u32 flags)
{
	struct conn *c = 0;
	u64 H = 0, hc, uv;
	u32 ref = 0, d, s;
	u64 *per;
	int i;
	u64 *h;

	conns_reap();
	for (i = 0; i < NCONN; i++) if (!conns[i].used && conns[i].per && conns[i].U == U) { c = &conns[i]; break; }
	for (i = 0; !c && i < NCONN; i++) if (!conns[i].used && !conns[i].per) c = &conns[i];
	for (i = 0; !c && i < NCONN; i++) if (!conns[i].used) c = &conns[i];
	if (!c) return (0);
	H = (u64)c->H;
	if (!H && (mach_vm_allocate(mach_task_self_, &H, vm_page_size, 1) != 0 || !H)) return (0);
	mzero((void *)H, vm_page_size);
	c->H = (u8 *)H;
	h = (u64 *)H;
	hc = share_region(task, H, 0x44, 0);
	if (!hc) return (0);
	if (c->per && c->U == U) { per = c->per; ref = c->per_ref; }
	else per = (u64 *)univ_alloc(U, 0x800, &ref);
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

/* reply of the CacheableGetData / CacheableControl routines when the handle names no cacheable (cacheableFromSession fails): a complex message with n empty
 * out-of-line buffers, their zero counts and the status -50 */
static void reply_no_data(u32 *r, u32 *q, u32 n)
{
	u32 size = 0x1c + 16 * n + 8 + 4 * n + 4, i, *w;

	for (i = 0; i < 32; i++) r[i] = 0;
	r[0] = 0x80000012; r[1] = size; r[2] = q[2]; r[5] = q[5] + 100; r[6] = n;
	w = r + 7;
	for (i = 0; i < n; i++, w += 4) w[2] = 0x01000100;	/* address 0, {deallocate 0, virtual copy, out-of-line}, size 0 */
	w[1] = 1;						/* NDR */
	w[2 + n] = (u32)-50;					/* after the n counts */
}

/* FSReservation, the cacheable factory 6 of CarbonCore (FSReservationCacheable in 26.7.2; research/docs/CORESERVICESD-WIRE.md): file names reserved by
 * the processes of a session.  CacheableControl 1 = acquire (a PackedFSReservationInfo, big-endian words), 2 = relinquish (the 8 bytes acquire gave).
 * Type 1 is shared (conflicts with type 2 only), type 2 exclusive (conflicts with both).  A conflict answers -47 with a binary property list
 * { kFSReservationPidArray: [ pid ] }.  The reservations of a process that died are dropped. */
#define RESV_HANDLE 6
#define NRESV 512
static struct resv { u32 sess, type, pid; u64 id; char path[1024]; } resvs[NRESV];
static u64 resv_next = 0x1000;

static u32 be32(const u8 *b) { return ((u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3]); }

static const void *resv_conflicts(u32 sess_port, u32 type, const char *path, u64 *len, cfref *data)
{
	static cfref key;
	cfref pids = 0, dict, value;
	int i;

	for (i = 0; i < NRESV; i++) {
		struct resv *v = &resvs[i];
		cfref n;
		int pid;

		if (!v->id || v->sess != sess_port || (type != 2 && v->type != 2) || !streq(v->path, path)) continue;
		if (!pids) pids = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
		pid = (int)v->pid;
		n = CFNumberCreate(0, 9 /* int */, &pid);
		CFArrayAppendValue(pids, n);
		CFRelease(n);
	}
	if (!pids) return (0);
	if (!key) key = K("kFSReservationPidArray");
	value = pids;
	dict = CFDictionaryCreate(0, &key, &value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	*data = CFPropertyListCreateData(0, dict, 200 /* binary */, 0, 0);
	CFRelease(dict);
	CFRelease(pids);
	*len = *data ? (u64)CFDataGetLength(*data) : 0;
	return (*data ? CFDataGetBytePtr(*data) : (const void *)"");
}

/* the status of CacheableControl; *out / *outlen: what goes back out of line */
static int resv_control(u32 sess_port, u32 pid, u32 cmd, const u8 *in, u32 len, const void **out_, u64 *outlen, cfref *data)
{
	static u64 given;
	int i, slot = -1;

	for (i = 0; i < NRESV; i++) if (resvs[i].id && kill((int)resvs[i].pid, 0) != 0 && *__error() == 3 /* ESRCH */) resvs[i].id = 0;
	if (cmd == 2) {
		u64 id;

		if (len != 8) return (-50);
		mcopy(&id, in, 8);
		for (i = 0; i < NRESV; i++) if (id && resvs[i].id == id && resvs[i].sess == sess_port) { resvs[i].id = 0; return (0); }
		return (-51);
	}
	if (cmd != 1) return (-4);
	/* kind 3 (a path) is what FSReservationAcquire sends; anything else makes no reservation: success with nothing back (the client reports ioErr) */
	if (len < 0x19 || be32(in) != 3) return (0);
	{
		u32 type = be32(in + 4), plen = be32(in + 0xc), z;
		const char *path = (const char *)in + 0x18;
		const void *c;

		if (!plen || plen > 1024 || plen > len - 0x18) return (0);
		for (z = 0; z < plen && path[z]; z++) ;
		if (z == plen) return (0);
		c = resv_conflicts(sess_port, type, path, outlen, data);
		if (c) { *out_ = c; return (-47); }
		if (type != 1 && type != 2) return (-50);
		for (i = 0; i < NRESV; i++) if (!resvs[i].id) { slot = i; break; }
		if (slot < 0) return (0);
		resvs[slot].sess = sess_port; resvs[slot].type = type; resvs[slot].pid = pid;
		mcopy(resvs[slot].path, path, z + 1);
		given = resvs[slot].id = resv_next++;
		*out_ = &given; *outlen = 8;
		return (0);
	}
}

static void reply_control(u32 *r, u32 *q, int status, const void *d, u64 len)
{
	u64 a = 0;
	int i;

	for (i = 0; i < 32; i++) r[i] = 0;
	if (len && !mach_vm_allocate(mach_task_self_, &a, len, 1)) mcopy((void *)a, d, len); else len = 0;
	r[0] = 0x80000012; r[1] = 0x3c; r[2] = q[2]; r[5] = q[5] + 100; r[6] = 1;
	mcopy(r + 7, &a, 8); r[9] = a ? 0x01000101 : 0x01000100; r[10] = (u32)len;	/* out of line, given away */
	r[12] = 1;									/* NDR */
	r[13] = (u32)len; r[14] = (u32)status;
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

/* ---- mounts and unmounts (_FSNodeServer_MountsChangedCallback -> _FSNodeServer_SyncAllUniverses, _FSNode_VolumeUnmounted) -------------------------------------
 * Apple's daemon is told by the kernel's notify keys and DiskArbitration; no one posts those keys on pearOS, so the kernel's file system event filter (EVFILT_FS, the
 * same on both systems) is watched by a thread, which wakes the request loop with a message: the universes are only ever touched by that loop. */
#define EVFILT_FS_ (-9)
#define MOUNTS_MSG 0x4d6e7473u
struct kev { u64 ident; short filter; u16 flags; u32 fflags; long data; void *udata; };
extern int kqueue(void);
extern int kevent(int kq, const struct kev *in, int nin, struct kev *out_, int nout, const void *timeout);
extern int pthread_create(void *t, const void *attr, void *(*fn)(void *), void *arg);
static u32 mounts_port;

/* DiskArbitration, the other source of Apple's daemon (_FileIDTree_DiskArbIdleCallback ...): a disk that appears, goes or changes its description (a volume
 * mounted, unmounted or renamed) wakes the request loop as a file system event does.  Without a diskarbitrationd the session is only silent. */
extern cfref DASessionCreate(cfref allocator);
extern void DASessionSetDispatchQueue(cfref session, void *queue);
extern void DARegisterDiskAppearedCallback(cfref session, cfref match, void (*cb)(cfref, void *), void *ctx);
extern void DARegisterDiskDisappearedCallback(cfref session, cfref match, void (*cb)(cfref, void *), void *ctx);
extern void DARegisterDiskDescriptionChangedCallback(cfref session, cfref match, cfref watch, void (*cb)(cfref, cfref, void *), void *ctx);
extern void *dispatch_queue_create(const char *label, void *attr);

static void mounts_wake(void)
{
	u32 m[6];

	m[0] = 0x14; m[1] = sizeof m; m[2] = mounts_port; m[3] = 0; m[4] = 0; m[5] = MOUNTS_MSG;	/* MAKE_SEND */
	mach_msg(m, 1, sizeof m, 0, 0, 0, 0);
}
static void disk_seen(cfref disk, void *ctx) { (void)disk; (void)ctx; if (logon) out("csd: DiskArbitration disk\n"); mounts_wake(); }
static void disk_changed(cfref disk, cfref keys, void *ctx) { (void)keys; disk_seen(disk, ctx); }
static void *disks_watch(void *arg)
{
	cfref s = DASessionCreate(0);

	(void)arg;
	if (!s) { out("csd: no DiskArbitration session\n"); return (0); }
	DARegisterDiskAppearedCallback(s, 0, disk_seen, 0);
	DARegisterDiskDisappearedCallback(s, 0, disk_seen, 0);
	DARegisterDiskDescriptionChangedCallback(s, 0, 0, disk_changed, 0);
	DASessionSetDispatchQueue(s, dispatch_queue_create("com.apple.coreservicesd.diskarbitration", 0));
	return (0);
}

static void *mounts_watch(void *arg)
{
	struct kev ch = { 0, EVFILT_FS_, 0x1 | 0x20, 0xffffffffu, 0, 0 }, ev;	/* EV_ADD | EV_CLEAR, every VQ_ note (the mount bits differ between the systems) */
	int kq = kqueue();

	(void)arg;
	if (kq < 0 || kevent(kq, &ch, 1, 0, 0, 0) < 0) { out("csd: no file system events\n"); return (0); }
	for (;;) {
		if (kevent(kq, 0, 0, &ev, 1, 0) < 1) continue;
		if (logon) { out("csd: file system event "); hex(ev.fflags, 8); out("\n"); }
		mounts_wake();
	}
}
/* the record leaves the volume list and the two look-up trees (device, volume reference number); its blocks stay allocated: a client may still hold references to them */
static void volume_remove(struct univ *U, u8 *rec, u32 ref)
{
	u8 *r = fit_root(U);
	u32 prev = *(u32 *)(rec + 8), next = *(u32 *)(rec + 0xc), dev = *(u32 *)(rec + 0x88), *s;

	if (prev) *(u32 *)(univ_addr(U, prev) + 0xc) = next; else *(u32 *)(r + 0x48) = next;
	if (next) *(u32 *)(univ_addr(U, next) + 8) = prev; else *(u32 *)(r + 0x4c) = prev;
	if (dev && tree_find(U, (u32 *)(r + 0x24), dev) == ref && (s = tree_slot(U, (u32 *)(r + 0x24), dev)) != 0) *s = 0;
	if (*(u32 *)(rec + 0x4c) && (s = tree_slot(U, (u32 *)r, *(u32 *)(rec + 0x4c))) != 0) *s = 0;
}
static void universe_drop_unmounted(struct univ *U)
{
	static u8 sf[SF_SIZE * 32];
	int n = getfsstat(sf, (int)sizeof sf, MNT_NOWAIT), i;
	u8 *rec = vol_first(U);

	if (n < 1 || !fit_root(U)) return;
	while (rec) {
		u8 *next = vol_next(U, rec);
		u32 ref = *(u32 *)(rec + 8) ? *(u32 *)(univ_addr(U, *(u32 *)(rec + 8)) + 0xc) : *(u32 *)(fit_root(U) + 0x48), at;
		int here = 0;

		for (i = 0; i < n && !here; i++) {
			u8 *st = sf + (u64)i * SF_SIZE;

			if (skip_fs(st) || *(u32 *)(st + 0x30) != *(u32 *)(rec + 0x88)) continue;
			if (vol_by_mount(U, (const char *)st + 0x58, &at) == rec) here = 1;
		}
		if (!here) volume_remove(U, rec, ref);
		rec = next;
	}
}
static void universes_sync_all(void)
{
	int i;
	u8 *rec;

	if (!g_sys) return;
	universe_drop_unmounted(g_sys);
	universe_sync(g_sys);
	for (i = 0; i < NUNIV; i++) {
		struct univ *U = &univs[i];

		if (!U->used || U == g_sys) continue;
		universe_drop_unmounted(U);
		for (rec = vol_first(g_sys); rec; rec = vol_next(g_sys, rec))
			if (!vol_by_mount(U, vol_str(g_sys, *(u32 *)(rec + 0xb0)), 0)) volume_add(U, 0, g_sys, rec);
	}
}

/* ---- the enumeration cache and the transactions of file operations (_FileIDTreeAddEnumerationCacheEntryInternal, _FileIDTreeUpdateDirCacheInternal,
 * _FileIDTree_BeginTransactionInternal, _FileIDTreeServer_TransactionCompleted, _FileIDTree_FSObjectChangedInternal) ------------------------------------------- */
static u8 *vol_of_vref(struct univ *U, int vref, u32 *refp)
{
	u8 *r = fit_root(U), *v;
	u32 vr = r ? tree_find(U, (u32 *)r, (u32)-vref) : 0;

	v = vr ? univ_addr(U, vr) : 0;
	if (!v || *(int *)(v + 0x4c) != -vref) return (0);
	if (refp) *refp = vr;
	return (v);
}
/* an entry of the enumeration cache of a volume (chain at +0x138 of its record): {pid, directory id, value, data, next}; the data begins with its own length */
static int enum_add(struct univ *U, u32 pid, int vref, u32 dir, u32 value, const u8 *data, u32 len)
{
	u8 *v = vol_of_vref(U, vref, 0);
	u32 size = data && len >= 4 ? *(const u32 *)data : 0, ref, nref = 0, dref = 0, total = 0, mine = 0;
	u32 *slot, *e = 0, *last = 0, *lastslot = 0, *myslot = 0, *n;

	if (!v || len < size) return (-35);
	for (slot = (u32 *)(v + 0x138); (ref = *slot) != 0; slot = e + 4) {
		e = (u32 *)univ_addr(U, ref);
		if (!e) return (-35);
		if (e[1] == dir) {
			u32 *old = e[3] ? (u32 *)univ_addr(U, e[3]) : 0;
			u32 osize = old ? *old : 0;
			int same = size == osize && e[2] == value;

			for (n = 0; same && (unsigned long)n < size; n = (u32 *)((unsigned long)n + 1)) same = ((u8 *)old)[(unsigned long)n] == data[(unsigned long)n];
			if ((size || osize) && !same) {
				u8 *d = size ? univ_alloc(U, size, &dref) : 0;

				if (size && !d) return (-35);
				if (d) mcopy(d, data, size);
				e[3] = dref;
			}
			e[2] = value; e[0] = pid;
			return (0);
		}
		if (e[0] == pid) { mine++; myslot = slot; }
		last = e; lastslot = slot; total++;
	}
	n = (u32 *)univ_alloc(U, 0x14, &nref);
	if (!n) return (-35);
	n[0] = pid; n[1] = dir; n[2] = value; n[3] = 0;
	if (size) {
		u8 *d = univ_alloc(U, size, &n[3]);

		if (!d) return (-35);
		mcopy(d, data, size);
	}
	/* more than 24 entries: the oldest one leaves, the process's own oldest when it holds more than 4 */
	if (mine > 4 && myslot) *myslot = ((u32 *)univ_addr(U, *myslot))[4];
	else if (total >= 0x19 && last && lastslot) *lastslot = last[4];
	n[4] = *(u32 *)(v + 0x138);
	*(u32 *)(v + 0x138) = nref;
	return (0);
}
static int enum_update(struct univ *U, int vref, u32 dir, const char *name)
{
	u8 *v = vol_of_vref(U, vref, 0), *node;
	u32 ref, *slot, *e;

	if (!v) return (-35);
	slot = (u32 *)(v + 0x138);
	while ((ref = *slot) != 0) {
		e = (u32 *)univ_addr(U, ref);
		if (!e) return (-35);
		if (e[1] == dir) {
			int kept = 0;

			if (name && e[3]) {	/* the data: {length, count, offset of the names, name offsets[]}: the last name leaves when it is this one */
				u32 *d = (u32 *)univ_addr(U, e[3]);

				if (d && d[1] >= 2) {
					u32 last = d[1] - 1;

					if (streq((const char *)d + d[2] + d[3 + last] + 1, name)) { d[1] = last; kept = 1; }
				}
			}
			node = node_by_id(U, v, dir, 0);
			if (node) { node[0x13] &= 0xfc; *(u32 *)(node + 0x20) = 0; }
			if (!kept) { *slot = e[4]; continue; }
		}
		e[2] = 0;
		slot = e + 4;
	}
	return (0);
}

/* depth-first search of the node with an id below `dir`: its parent, and the path of names from `dir` */
static u8 *node_search(struct univ *U, u8 *dir, u32 id, u8 **parent, char *path, u32 len, u32 max, int depth)
{
	u32 ref = first_child(U, dir);

	if (depth > 64) return (0);
	while (ref && (int)ref >= 0) {
		u32 *e = (u32 *)univ_addr(U, ref);
		const char *nm;
		u32 n, at = len;
		u8 *found;

		if (!e) break;
		n = e[0] & 0x3ff;
		nm = (const char *)univ_addr(U, e[1]);
		if (path && nm) {
			if (at + n + 2 > max) return (0);
			if (at) path[at++] = '/';
			mcopy(path + at, nm, n);
			at += n;
			path[at] = 0;
		}
		if (e[7] == id) { if (parent) *parent = dir; return ((u8 *)e); }
		found = node_search(U, (u8 *)e, id, parent, path, at, max, depth + 1);
		if (found) return (found);
		if (path) path[len] = 0;
		ref = e[3];
	}
	return (0);
}
/* _FSNodeGetPathFromFileIDInternal: the path below the root directory of the volume (id 1 is taken for 2) */
static int path_of_id(struct univ *U, int vref, u32 id, char *path, u32 max)
{
	u8 *v = vol_of_vref(U, vref, 0), *root;

	path[0] = 0;
	if (!v) return (-35);
	if (id == 1) id = 2;
	root = node_by_id(U, v, 2, 0);
	if (!root) return (-43);
	if (id == 2) return (0);
	return (node_search(U, root, id, 0, path, 0, max, 0) ? 0 : -43);
}
/* the entry of a path below the root directory, and its parent; 0 when it has none */
static u8 *node_of_path(struct univ *U, u8 *v, const char *p, u8 **parent)
{
	u8 *cur = node_by_id(U, v, 2, 0), *up = 0;

	while (cur && *p) {
		u32 len = 0, hf = 0;

		while (p[len] && p[len] != '/') len++;
		if (len) {
			up = cur;
			u32 h = name_hash((const u8 *)p, len, vol_case_sensitive(v), &hf);
			cur = find_child(U, cur, (const u8 *)p, len, h, hf);
		}
		p += len;
		while (*p == '/') p++;
	}
	if (parent) *parent = up;
	return (cur);
}
static void node_forget(struct univ *U, u8 *v, u8 *node, int depth)	/* the ids of an entry and of everything below it leave the id tree */
{
	u32 ref = first_child(U, node), *slot;

	while (depth < 64 && ref && (int)ref >= 0) {
		u8 *e = univ_addr(U, ref);

		if (!e) break;
		node_forget(U, v, e, depth + 1);
		ref = *(u32 *)(e + 0xc);
	}
	slot = tree_slot(U, (u32 *)(v + 0x28), *(u32 *)(node + 0x1c));
	if (slot) *slot = 0;
}
/* a file operation that succeeded: without a second path the object is gone, with one it was renamed or moved; the entry keeps its id and children */
static void object_changed(struct univ *U, int vref, const char *from, const char *to)
{
	u32 vr = 0, len, hf = 0, hash, eref, nref = 0, at;
	u8 *v = vol_of_vref(U, vref, &vr), *node, *parent = 0, *np, *nm;
	const char *base = to;
	static char dir[1024];

	if (!v) return;
	{ long tv[2] = { 0, 0 }; gettimeofday(tv, 0); *(u32 *)(v + 0xdc) = (u32)tv[0]; *(u32 *)(v + 0xe0) = (u32)tv[1] * 1000; }
	node = node_of_path(U, v, from, &parent);
	if (!node || !parent) return;
	eref = tree_find(U, (u32 *)(v + 0x28), *(u32 *)(node + 0x1c));
	if (!eref) return;
	if (!to || !*to) {
		node_unlink(U, parent, node);
		node_forget(U, v, node, 0);
		return;
	}
	for (at = 0; to[at]; at++) if (to[at] == '/') base = to + at + 1;
	len = (u32)(base - to);
	if (len >= sizeof dir) return;
	mcopy(dir, to, len);
	dir[len ? len - 1 : 0] = 0;
	np = node_of_path(U, v, dir, 0);
	if (!np) { node_unlink(U, parent, node); node_forget(U, v, node, 0); return; }	/* moved below a directory that has no entry: nothing to keep it under */
	len = (u32)slen(base);
	nm = univ_alloc(U, len, &nref);
	if (!nm) return;
	mcopy(nm, base, len);
	node_unlink(U, parent, node);
	hash = name_hash((const u8 *)base, len, vol_case_sensitive(v), &hf);
	{	/* an entry already under the new name is replaced */
		u8 *old = find_child(U, np, (const u8 *)base, len, hash, hf);

		if (old && old != node) { node_unlink(U, np, old); node_forget(U, v, old, 0); }
	}
	*(u32 *)node = hash;
	*(u32 *)(node + 4) = nref;
	*(u32 *)(node + 0x10) = (*(u32 *)(node + 0x10) & ~0x50000000u) | hf;
	child_insert(U, np, eref);
}

#define NTRANS 256
static struct trans { u32 id, pid; int vref, used, completed; char from[1024], to[1024]; } trans[NTRANS];
static u32 next_trans = 1;
static int trans_begin(struct univ *U, u32 pid, int vref, u32 id1, const char *name1, u32 id2, const char *name2, u32 *idout, char *from, char *to, int *exists)
{
	static int oldest;
	struct trans *t;
	int kr, i;
	u32 at;

	from[0] = to[0] = 0;
	*exists = 0;
	if (!*name1) name1 = 0;
	if (!*name2) name2 = 0;
	if (id1 == 2 ? (!name1 || id2 == 1) : (id1 == 1 || id2 == 1)) return (-36);
	if (!id1 && !name1) return (-35);
	kr = path_of_id(U, vref, id1, from, 1024);
	if (kr) return (kr);
	if (name1) {
		at = (u32)slen(from);
		if (at + slen(name1) + 2 >= 1024) return (-37);
		if (at) from[at++] = '/';
		mcopy(from + at, name1, slen(name1) + 1);
	}
	if (name2 || id2) {
		kr = path_of_id(U, vref, id2 ? id2 : id1, to, 1024);
		if (kr) return (kr);
		if (name2) {
			at = (u32)slen(to);
			if (at + slen(name2) + 2 >= 1024) return (-37);
			if (at) to[at++] = '/';
			mcopy(to + at, name2, slen(name2) + 1);
		}
	} else {
		u8 *v = vol_of_vref(U, vref, 0);

		*exists = v && name1 && node_of_path(U, v, from, 0) != 0;
	}
	for (i = 0; i < NTRANS && trans[i].used; i++) { }
	if (i == NTRANS) { i = oldest; oldest = (oldest + 1) % NTRANS; }
	t = &trans[i];
	t->used = 1; t->completed = 0; t->pid = pid; t->vref = vref; t->id = next_trans++;
	mcopy(t->from, from, slen(from) + 1);
	mcopy(t->to, to, slen(to) + 1);
	*idout = t->id;
	return (0);
}
/* result 0: the operation succeeded: every universe the process is connected to is updated and the record stays; else the record is dropped */
static int trans_end(u32 pid, u32 id, u32 result)
{
	int i, u;

	for (i = 0; i < NTRANS; i++) if (trans[i].used && trans[i].id == id && trans[i].pid == pid) break;
	if (i == NTRANS) return (-50);
	if (result) { trans[i].used = 0; return (0); }
	if (!trans[i].completed)
		for (u = 0; u < NUNIV; u++)
			if (univs[u].used && conn_find(pid, univs[u].uid))
				object_changed(&univs[u], trans[i].vref, trans[i].from, trans[i].to);
	trans[i].completed = 1;
	return (0);
}

#include "clv.h"
#include "compmgr.h"

/* the reply of CacheableGetDataWithDomains: the system, local and user arrays, out of line */
static void reply_arrays(u32 *r, u32 *q, struct carr *a, struct carr *b, struct carr *c)
{
	struct carr *v[3] = { a, b, c };
	int i;

	for (i = 0; i < 32; i++) r[i] = 0;
	r[0] = 0x80000012; r[1] = 0x64; r[2] = q[2]; r[5] = q[5] + 100; r[6] = 3;
	r[19] = 0; r[20] = 1;							/* NDR */
	for (i = 0; i < 3; i++) {
		u64 len = v[i]->p ? 16 + (u64)v[i]->room * v[i]->size : 0, m = 0;

		if (len && !mach_vm_allocate(mach_task_self_, &m, len, 1)) mcopy((void *)m, v[i]->p, len); else len = 0;
		mcopy(r + 7 + 4 * i, &m, 8);
		r[9 + 4 * i] = m ? 0x01000101 : 0x01000100; r[10 + 4 * i] = (u32)len;
		r[21 + i] = (u32)len;
	}
}

/* ServerStatus (10051): the diagnostics text, or with "-extended" an XML property list; only root is answered with data (scserver_ServerStatusWithResult_rpc) */
extern int getpid(void);
extern cfref CFStringCreateWithFormat(cfref alloc, cfref options, cfref format, ...);
extern cfref CFStringCreateExternalRepresentation(cfref alloc, cfref s, u32 enc, u8 loss);
static u32 msgs_handled;

static cfref status_data(const char *args)
{
	cfref f, s, d;
	int pid = getpid(), n = (int)msgs_handled;

	if (clv_has(args, "-extended")) {
		cfref num[2], key[2], server, top, k;

		num[0] = CFNumberCreate(0, 9, &pid); num[1] = CFNumberCreate(0, 9, &n);
		key[0] = K("pid"); key[1] = K("ctMsgs");
		server = CFDictionaryCreate(0, key, num, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
		k = K("server");
		top = CFDictionaryCreate(0, &k, &server, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
		d = CFPropertyListCreateData(0, top, 100 /* XML */, 0, 0);
		CFRelease(top); CFRelease(k); CFRelease(server); CFRelease(key[0]); CFRelease(key[1]); CFRelease(num[0]); CFRelease(num[1]);
		return (d);
	}
	f = K("Server pid: %d, %d session messages\n    %d msgs handled\n");
	s = CFStringCreateWithFormat(0, 0, f, pid, n, n);
	d = CFStringCreateExternalRepresentation(0, s, 0 /* MacRoman */, '.');
	CFRelease(s); CFRelease(f);
	return (d);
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
	mach_port_allocate(mach_task_self_, 1, &mounts_port);
	mach_port_insert_member(mach_task_self_, mounts_port, pset);
	{ void *t; pthread_create(&t, 0, mounts_watch, 0); pthread_create(&t, 0, disks_watch, 0); }
	if (logon) out("csd: ready\n");
	for (;;) {
		u32 id, *trailer, uid, pid, local, size;

		if (mach_msg(buf, RCV_OPT, 0, sizeof(buf), pset, 0, 0) != 0) continue;
		id = buf[5]; size = buf[1]; local = buf[3];
		if (local == mounts_port) { if (id == MOUNTS_MSG) universes_sync_all(); continue; }
		trailer = buf + ((size + 3) & ~3u) / 4;
		uid = trailer[6]; pid = trailer[10];		/* audit token: euid = val[1], pid = val[5] (trailer: type, size, seqno, sender x2, then the token) */
		if (logon) { out("csd: id "); hex(id, 8); out(" size "); hex(size, 8); out(" uid "); hex(uid, 8); out(" pid "); hex(pid, 8); out("\n"); }
		if (buf[2] == 0) continue;
		msgs_handled++;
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
		case 10051: {				/* ServerStatus(arguments): reply reuses the layout of CacheableControl's: out-of-line data, its count, a flag byte */
			u64 addr;

			if (!(buf[0] & 0x80000000u) || buf[6] != 1 || size != 0x38 || ((const u8 *)buf)[0x27] != 1 || buf[10] != buf[13]) {
				reply_simple(rep, buf, 0x24, -300);
				mach_msg(rep, 1, rep[1], 0, 0, 0, 0); mach_msg_destroy(buf); continue;
			}
			mcopy(&addr, buf + 7, 8);
			if (uid != 0 && trailer[8] != 0) reply_control(rep, buf, 0, 0, 0);	/* neither euid nor ruid root: no data, flag 0 */
			else {
				static char args[0x2000];
				cfref d = 0;

				if (buf[10] < 0x2000) {
					if (buf[10]) mcopy(args, (const void *)addr, buf[10]);
					args[buf[10]] = 0;
					d = status_data(args);
				}
				reply_control(rep, buf, 1, d ? CFDataGetBytePtr(d) : 0, d ? (u64)CFDataGetLength(d) : 0);
				if (d) CFRelease(d);
			}
			if (addr && buf[10]) mach_vm_deallocate(mach_task_self_, addr, buf[10]);
			mach_msg(rep, 1, rep[1], 0, 0, 0, 0);
			continue;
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
		case 17020:				/* FileIDTree GetCurrentFModWatchEventID: the FSEvents id (ioctl on /dev/fsevents; 0 when it cannot be read, as Apple's) */
			reply_simple(rep, buf, 0x2c, 0);
			*(u64 *)((u8 *)rep + 0x24) = fsevents_id();
			break;
		case 17021:				/* ResetCurrentFModWatchEventID(uid-less, u64 id): the seed of the FSEvents watch; nothing is kept here */
			if (size != 0x28) { reply_simple(rep, buf, 0x24, -304); break; }
			reply_simple(rep, buf, 0x24, 0); break;
		case 17019:				/* two routines of the subsystem that answer a header-only request with success (seen on Apple's: size 0x24, return code 0) */
		case 17022:
			reply_simple(rep, buf, 0x24, 0); break;
		case 17023: {				/* GetBootGUID: a random UUID made at the first request, one byte per word; word 0x64 = 1 */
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
		case 17027: {				/* InitVCBFields(uid, vref, name, create date, backup date, signature fields): the volume's name and its root node */
			u32 cnt = buf[11], al = (cnt + 3) & ~3u;
			struct conn *c = conn_find(pid, buf[8]);
			u8 ok = 0;

			if (size != al + 0x50 || cnt > 0x400) { reply_simple(rep, buf, 0x24, -309); mach_msg(rep, 1, rep[1], 0, 0, 0, 0); continue; }
			{ u32 z; for (z = 0; z < cnt && ((const char *)(buf + 12))[z]; z++) ; if (z == cnt) { reply_simple(rep, buf, 0x24, -309); mach_msg(rep, 1, rep[1], 0, 0, 0, 0); continue; } }
			reply_simple(rep, buf, 0x28, 0);
			if (c && c->U) {
				u32 *nm = buf + 12;
				const char *name = (const char *)nm;
				u8 *r = fit_root(c->U), *rec;
				int vref = (short)buf[9];
				u32 vr = r ? tree_find(c->U, (u32 *)r, (u32)-vref) : 0;
				const u8 *f = (const u8 *)buf + 0x30 + al;

				rec = vr ? univ_addr(c->U, vr) : 0;
				if (rec && *(int *)(rec + 0x4c) == -vref) {
					if (rec[0x113] & 0x10) ok = 1;
					else if ((int)*(u32 *)(rec + 0x110) < 0 && name[0] && vcb_name(c->U, rec, vr, vref, name) == 0) {
						mcopy(rec + 0xcc, f, 16);
						*(u16 *)(rec + 0x124) = *(const u16 *)(f + 0x14);
						*(u16 *)(rec + 0x126) = *(const u16 *)(f + 0x18);
						*(u16 *)(rec + 0x128) = *(const u16 *)(f + 0x1c);
						*(u32 *)(rec + 0x12c) = *(const u32 *)(f + 0x10);
						rec[0x113] |= 0x10;
						ok = 1;
					}
				}
			}
			*((u8 *)rep + 0x24) = ok;
			break;
		}
		case 17033: {				/* GetByRelativePath(uid, vref, parent id, path, options): the file id of the entry, made when it is not there */
			u32 cnt = buf[12], al = (cnt + 3) & ~3u, fid = 0;
			struct conn *c = conn_find(pid, buf[8]);
			u8 ok = 0;

			if (size != al + 0x38 || cnt > 0x400) { reply_simple(rep, buf, 0x24, -300); mach_msg(rep, 1, rep[1], 0, 0, 0, 0); continue; }
			{ u32 z; for (z = 0; z < cnt && ((const char *)(buf + 13))[z]; z++) ; if (z == cnt) { reply_simple(rep, buf, 0x24, -309); mach_msg(rep, 1, rep[1], 0, 0, 0, 0); continue; } }
			reply_simple(rep, buf, 0x30, 0);
			if (c && c->U && path_get(c->U, (short)buf[9], buf[10], (const char *)(buf + 13), buf[(0x34 + al) / 4] & 7, &fid) == 0) ok = 1;
			*(u32 *)((u8 *)rep + 0x24) = ok ? fid : 0;
			*(u32 *)((u8 *)rep + 0x28) = 0;
			*((u8 *)rep + 0x2c) = ok;
			break;
		}
		case 17028:				/* SyncVolumeInfo(uid, vref): the time of the last sync */
		case 17029:				/* SetVolumeCapabilities(uid, vref, capability word) */
		case 17030:				/* SetVolumeSupportedAttributes(uid, vref, 10 words) */
		case 17031:				/* SetVolumeEncodingsMask(uid, vref, mask) */
		case 17032:				/* ChangeVolumeFlags(uid, vref, set, clear) */
		case 17034:				/* SetNodeType(uid, vref, id, type) */
		case 17035: {				/* SetEntryValence(uid, vref, id, valence, time) */
			static const u32 want[] = { 0x28, 0x2c, 0x50, 0x30, 0x30, 0x30, 0x34 };
			u32 w = want[id <= 17032 ? id - 17028 : id - 17034 + 5];
			struct conn *c = conn_find(pid, buf[8]);
			u8 ok = 0, *rec = 0, *r;
			int vref = (short)buf[9];
			u32 vr;

			if (size != w) { mach_msg_destroy(buf); continue; }
			reply_simple(rep, buf, 0x28, 0);
			if (id == 17032 && ((buf[10] | buf[11]) & 0xff7fc3ffu)) { *((u8 *)rep + 0x24) = 0x12; break; }
			if (c && c->U) {
				struct univ *U = c->U;

				r = fit_root(U);
				vr = r ? tree_find(U, (u32 *)r, (u32)-vref) : 0;
				rec = vr ? univ_addr(U, vr) : 0;
				if (rec && *(int *)(rec + 0x4c) != -vref) rec = 0;
				if (id == 17032) {
					struct univ *S = univ_for_uid(0);
					int i;

					if (!(buf[10] >> 23 & 1) && S) {		/* every universe: the system's and all users' */
						ok = 1;
						for (i = 0; i < NUNIV; i++) if (univs[i].used) {
							u32 q = 0, *rr = (u32 *)fit_root(&univs[i]);
							u8 *x = rr ? univ_addr(&univs[i], tree_find(&univs[i], rr, (u32)-vref)) : 0;
							(void)q;
							if (x && *(int *)(x + 0x4c) == -vref) *(u32 *)(x + 0x110) = (~buf[11] & *(u32 *)(x + 0x110)) | buf[10]; else if (&univs[i] == S) ok = 0;
						}
					} else if (rec) { *(u32 *)(rec + 0x110) = (~buf[11] & *(u32 *)(rec + 0x110)) | buf[10]; ok = 1; }
				} else if (rec) {
					switch (id) {
					case 17028: { u32 tv[4]; (void)tv; *(u32 *)(rec + 0xc8) = (u32)now_secs(); ok = 1; break; }
					case 17029:
						if ((int)*(u32 *)(rec + 0x110) < 0 && *(u32 *)(rec + 0xe4) != buf[10]) break;
						*(u32 *)(rec + 0xe4) = buf[10]; ok = 1; break;
					case 17030:
						if ((*(u32 *)(rec + 0x110) >> 30) & 1) break;
						mcopy(rec + 0xe8, buf + 10, 40); *(u32 *)(rec + 0x110) |= 0x40000000u; ok = 1; break;
					case 17031: *(u64 *)(rec + 0x130) |= *(u64 *)(buf + 10); ok = 1; break;
					case 17034: case 17035: {
						u32 nid = buf[10];
						u8 *n;

						if ((int)*(u32 *)(rec + 0x110) >= 0) break;
						if (id == 17034 && nid - 1 < 2) break;
						if (id == 17035 && nid == 1) break;
						n = node_by_id(U, rec, nid, 0);
						if (!n || n == rec) break;
						if (id == 17034) *(u32 *)(n + 0x10) = (buf[11] & 7) | (*(u32 *)(n + 0x10) & 0xfffffff8u);
						else {
							u32 tm = buf[12], now = (u32)now_secs();

							if (now == tm) tm = 0;
							*(u32 *)(n + 0x20) = tm;
							*(u32 *)(n + 0x10) = (*(u32 *)(n + 0x10) & 0xfcffffffu) + (now != buf[12] ? 0x1000000u : 0) + 0x2000000u;
							*(u32 *)(n + 0x24) = buf[11];
						}
						ok = 1; break;
					}
					}
				}
			}
			*((u8 *)rep + 0x24) = ok;
			break;
		}
		case 13004: case 13005: case 13006: case 13007: case 13008: {	/* CSSeed: every routine of the server answers KERN_FAILURE ("CSSeed is not implemented in coreservicesd"); a request of the wrong size is refused first */
			static const u32 want[] = { 0x18, 0x424, 0x420, 0x24, 0x2c };

			reply_simple(rep, buf, 0x24, size == want[id - 13004] ? 5 : -304);
			break;
		}
		case 10011:				/* CreateCacheableFromFrameworkSymbol(factory, name): factories 0 (ComponentMgr), 3 (CLVCacheable) and 6 (FSReservation) are served; for the others the answer is success with no handle, as when Apple's findOrCreateCacheable gives none */
			if (size != 0x128) { reply_simple(rep, buf, 0x24, -304); break; }
			if (logon) { out("csd: cacheable factory "); hex(buf[9], 8); out(" name "); out((const char *)(buf + 10)); out("\n"); }
			reply_simple(rep, buf, 0x28, 0);
			if (buf[9] == 6) rep[9] = RESV_HANDLE;
			else if (buf[9] == 0) { comp_scan(); rep[9] = COMP_HANDLE; }
			else if (buf[9] == 3) { if (!clv_table) clv_scan(); rep[9] = CLV_HANDLE; }
			break;
		case 10012:				/* CacheableFlushCache(handle): the lazy values are read again; -50 for no such cacheable */
			if (size != 0x28) { reply_simple(rep, buf, 0x24, -304); break; }
			reply_simple(rep, buf, 0x28, 0);
			if (buf[9] == CLV_HANDLE && clv_table) clv_scan();
			else if (buf[9] == COMP_HANDLE && comp_scanned) comp_scan();
			else rep[9] = (u32)-50;
			break;
		case 10013: case 10015:		/* CacheableGetData(handle, ...), ...WithDomains */
			if (size != 0x2c) { reply_simple(rep, buf, 0x24, -304); break; }
			if (id == 10013 && buf[9] == CLV_HANDLE) {	/* {process options, handle, kind}: kind 1 is the table */
				if (buf[10] != 1) reply_control(rep, buf, -50, 0, 0);
				else reply_control(rep, buf, clv_table ? 0 : -108, clv_table, clv_size);
				break;
			}
			if (buf[9] == COMP_HANDLE && comp_scanned) {	/* {process options, handle, command} */
				u32 what = buf[10] & 0xfffffff;

				if (id == 10013) {
					if (what == 2 && buf[10] >> 28 < COMP_ARCHS) {
						struct carr *d = comp_user_array(uid, buf[10] >> 28, 2);

						if (!d) d = &comp_dates;
						reply_control(rep, buf, 0, d->p, 16 + (u64)d->room * d->size);
					}
					else reply_control(rep, buf, -50, 0, 0);
					break;
				}
				if (comp_select(buf[10], 0, uid)) { reply_arrays(rep, buf, comp_select(buf[10], 0, uid), comp_select(buf[10], 1, uid), comp_select(buf[10], 2, uid)); break; }
				reply_simple(rep, buf, 0x24, -50); break;
			}
			reply_no_data(rep, buf, id == 10013 ? 1 : 3); break;
		case 10014:				/* CacheableGetDataWithStringKey(handle, key[256]) */
			if (size != 0x128) { reply_simple(rep, buf, 0x24, -304); break; }
			reply_no_data(rep, buf, 1); break;
		case 10016: case 10017: case 10018: {	/* CacheableControl, ...WithStringKey, ...WithDomains: the out-of-line arguments of the request are released */
			u32 want = id == 10016 ? 0x44 : id == 10017 ? 0x140 : 0x6c, descs = id == 10018 ? 3 : 1;

			if (!(buf[0] & 0x80000000u) || buf[6] != descs || size != want) { reply_simple(rep, buf, 0x24, -304); mach_msg(rep, 1, rep[1], 0, 0, 0, 0); mach_msg_destroy(buf); continue; }
			/* 10018 {3 descriptors at 0x1c, 0x2c, 0x3c; NDR; process options 0x54, handle 0x58, command 0x5c}: the ComponentMgr push, answered like GetData command 0 */
			if (id == 10018 && buf[22] == COMP_HANDLE && comp_scanned) {
				const u8 *p[3];
				u32 len[3], cmd = buf[23];
				int k;

				for (k = 0; k < 3; k++) {
					u64 addr;

					mcopy(&addr, buf + 7 + 4 * k, 8);
					p[k] = (const u8 *)addr; len[k] = buf[10 + 4 * k];
				}
				if (comp_push(uid, cmd, p, len)) reply_simple(rep, buf, 0x24, -50);
				else reply_arrays(rep, buf, comp_select(cmd & 0x70000000, 0, uid), comp_select(cmd & 0x70000000, 1, uid), comp_select(cmd & 0x70000000, 2, uid));
			} else if (id == 10016 && buf[14] == RESV_HANDLE) {
				u64 addr, outlen = 0;
				const void *o = 0;
				cfref data = 0;
				int st;

				mcopy(&addr, buf + 7, 8);
				st = resv_control(buf[3], pid, buf[15], (const u8 *)addr, addr && buf[16] <= buf[10] ? buf[16] : 0, &o, &outlen, &data);
				reply_control(rep, buf, st, o, outlen);
				if (data) CFRelease(data);
			} else if (id == 10016 && buf[14] == CLV_HANDLE) reply_control(rep, buf, -417, 0, 0);	/* CLVCacheable::Control */
			else reply_no_data(rep, buf, id == 10018 ? 3 : 1);
			mach_msg(rep, 1, rep[1], 0, 0, 0, 0);
			buf[2] = 0;				/* the reply right is used */
			mach_msg_destroy(buf); continue;
		}
		case 17036:				/* FileIDTree UpdateDirCache(uid, vref, directory id, name) */
		case 17039: {				/* AddEnumerationCacheEntry(uid, vref, directory id, value, data) */
			u32 want = id == 17036 ? 0x44 : 0x48, su, count, ok = 0;
			u64 addr;

			if (!(buf[0] & 0x80000000u) || buf[6] != 1 || size != want) { reply_simple(rep, buf, 0x24, -304); mach_msg(rep, 1, rep[1], 0, 0, 0, 0); mach_msg_destroy(buf); continue; }
			mcopy(&addr, buf + 7, 8);
			su = buf[13];
			count = buf[id == 17036 ? 16 : 17];
			if (conn_find(pid, su)) {
				struct univ *U = univ_for_uid(su);

				if (U && id == 17036) ok = enum_update(U, (short)buf[14], buf[15], count && addr && !((const char *)addr)[count - 1] ? (const char *)addr : 0) == 0;
				else if (U) ok = enum_add(U, pid, (short)buf[14], buf[15], buf[16], (const u8 *)addr, count) == 0;
			}
			if (addr && count) mach_vm_deallocate(mach_task_self_, addr, count);
			reply_simple(rep, buf, 0x28, 0); rep[9] = ok; break;
		}
		case 17037: {				/* BeginTransaction(uid, x, vref, id1, name1, id2, name2, max1, max2): the two paths and the transaction id */
			static char n1[1024], n2[1024], from[1024], to[1024];
			const u8 *b = (const u8 *)buf;
			u32 l1, l2 = 0, p1, id2 = 0, tid = 0, c1 = 0, c2 = 0, i2;
			u64 a1 = 0, a2 = 0;
			int exists = 0, ok = 0;

			l1 = size >= 0x38 ? buf[13] : 0xffffffffu;
			p1 = (l1 + 3) & ~3u;
			if (l1 && l1 <= 1024 && 0x38 + p1 + 12 <= size) { id2 = *(const u32 *)(b + 0x38 + p1); l2 = *(const u32 *)(b + 0x38 + p1 + 8); }
			if (!l2 || l2 > 1024 || size != 0x4c + p1 + ((l2 + 3) & ~3u)) { reply_simple(rep, buf, 0x24, -304); break; }
			mcopy(n1, b + 0x38, l1); n1[l1 - 1] = 0;
			mcopy(n2, b + 0x38 + p1 + 12, l2); n2[l2 - 1] = 0;
			if (conn_find(pid, buf[8])) {
				struct univ *U = univ_for_uid(buf[8]);

				ok = U && trans_begin(U, pid, (short)buf[10], buf[11], n1, id2, n2, &tid, from, to, &exists) == 0;
			}
			if (ok) {
				c1 = from[0] ? (u32)slen(from) + 1 : 0;
				c2 = to[0] ? (u32)slen(to) + 1 : 0;
				if (c1 && !mach_vm_allocate(mach_task_self_, &a1, c1, 1)) mcopy((void *)a1, from, c1); else c1 = 0;
				if (c2 && !mach_vm_allocate(mach_task_self_, &a2, c2, 1)) mcopy((void *)a2, to, c2); else c2 = 0;
			}
			for (i2 = 0; i2 < 32; i2++) rep[i2] = 0;
			rep[0] = 0x80000012; rep[1] = 0x58; rep[2] = buf[2]; rep[5] = id + 100; rep[6] = 2;
			mcopy(rep + 7, &a1, 8); rep[9] = a1 ? 0x01000101 : 0x01000100; rep[10] = c1;	/* out of line, given away */
			mcopy(rep + 11, &a2, 8); rep[13] = a2 ? 0x01000101 : 0x01000100; rep[14] = c2;
			rep[16] = 1;								/* NDR */
			rep[17] = tid; rep[18] = c1; rep[19] = c2; rep[20] = (u32)exists; rep[21] = (u32)ok;
			break;
		}
		case 17038:				/* EndTransaction(transaction id, result) */
			if (size != 0x28) { reply_simple(rep, buf, 0x24, -304); break; }
			reply_simple(rep, buf, 0x28, 0); rep[9] = trans_end(pid, buf[8], buf[9]) == 0; break;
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
