/* ComponentMgr, the cacheable factory 0 of CarbonCore (SCComponentsCacheable; _searchForComponents, _addOneComponent, addComponentsInResourceFile,
 * addActualComponentData, _preRegisterSystemComponent, ResolveComponentPlatformPtr, getNextFileReference in 26.7.2).  The 'thng' and 'thga' resources of the
 * bundles of /System/Library/Components and /Library/Components are answered as arrays of fixed records.  If the daemon gives no handle, the client registers no
 * system component at all.  Included by coreservicesd.c after clv.h.
 *
 * An array: u32 seed, u32 count, u32 room, u32 entry size, then the room; all big-endian.
 * Component record (228): type, u16 id, u32 and u16 of the trailing extension, code type and id, u32 platform, u32 registry id (platform << 20 | domain | file),
 *   description (type, subtype, manufacturer, flags, mask), version, register flags, u16 icon family, then name, icon and info (type, u16 id).
 * File reference (2308): u32 index, u32 bundle, u32 length of the flattened FSRef, bundle identifier[256], flattened FSRef: the 'path' form
 *   (u32 size, 'path', the path), which __FSFlattenFSRef itself writes for volumes without persistent file ids and __FSUnflattenFSRef reads.
 * The user's domain: the daemon does not read home directories.  The client compares the dates of its component directories with the ones the daemon
 * holds (GetData command 2); when they differ it scans them itself and pushes three arrays (records, file references, dates) with ControlWithDomains
 * command 3 (SCComponentsCacheable::ControlWithDomains), which are kept per uid and platform and served as the third domain.
 * Not served: the legacy 'thng' files outside bundles and 'thn#' lists. */

#define COMP_HANDLE 100
#define COMP_REC 228
#define COMP_REF 2308
#define COMP_ARCHS 5		/* platform codes 5..9; 8 is x86_64 */
struct carr { u8 *p; u32 count, room, size; };
static struct comp_domain { struct carr comps[COMP_ARCHS], refs; } comp_dom[3];	/* system, local, and the empty arrays of a user who pushed nothing */
static struct carr comp_dates;	/* no dates: the client then scans and pushes */
#define COMP_USERS 8
static struct comp_user { int used; u32 uid; struct carr a[COMP_ARCHS][3]; } comp_users[COMP_USERS];	/* records, file references, dates */
static u32 comp_seed, comp_scanned;

static u32 rd32(const u8 *p) { return ((u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]); }
static u32 rd16(const u8 *p) { return ((u32)p[0] << 8 | p[1]); }

static void comp_array(struct carr *a, u32 room, u32 size)
{
	if (a->p) free(a->p);
	a->count = 0; a->room = room; a->size = size;
	if (!(a->p = calloc(1, 16 + (unsigned long)room * size))) { a->room = 0; return; }
	clv_put(clv_put(clv_put(clv_put(a->p, ++comp_seed), 0), room), size);
}
static u8 *comp_grow(struct carr *a)	/* the next free entry, the room doubled when full */
{
	if (!a->p) return (0);
	if (a->count == a->room) {
		u8 *p = a->room < 2048 ? calloc(1, 16 + (unsigned long)a->room * 2 * a->size) : 0;

		if (!p) return (0);
		mcopy(p, a->p, 16 + (unsigned long)a->count * a->size);
		free(a->p);
		a->p = p; a->room *= 2;
		clv_put(p + 8, a->room);
	}
	clv_put(a->p + 4, a->count + 1);
	return (a->p + 16 + (unsigned long)a->count++ * a->size);
}
static u8 *comp_read(const char *file, long *len)	/* a whole regular file, NUL after it */
{
	u8 st[144], *buf;
	long size, n, got = 0;
	int fd = open(file, 0);

	if (fd < 0) return (0);
	if (fstat(fd, st) || (*(u16 *)(st + 4) & 0xf000) != 0x8000 || (size = *(long *)(st + 0x60)) <= 0 || size > (64 << 20) || !(buf = malloc((unsigned long)size + 1))) { close(fd); return (0); }
	while (got < size && (n = read(fd, buf + got, (unsigned long)(size - got))) > 0) got += n;
	close(fd);
	buf[got] = 0; *len = got;
	return (buf);
}

/* one 'thng' or 'thga' resource for one platform code; 0 when it has no code for it */
static int comp_record(u8 *r, const u8 *d, u32 len, int alias, u32 arch)
{
	u32 i, n, end;

	mcopy(r, alias ? "thga" : "thng", 4);
	if (len < 0x2c) return (0);
	if (alias) {
		mcopy(r + 0x1c, d, 20);
		if (len >= 0x40) mcopy(r + 0x4c, d + 0x2c, 20);
		if (len >= 0x46) mcopy(r + 6, d + 0x40, 6);
	} else {
		if (len < 0x3a || !(rd32(d + 0x30) & 8) || (n = rd32(d + 0x36)) > (len - 0x3a) / 12) return (0);	/* without platform entries no code fits */
		for (i = 0; i < n && rd16(d + 0x3a + i * 12 + 10) != arch; i++) ;
		if (i == n) return (0);
		mcopy(r + 0x1c, d, 20);
		mcopy(r + 0x28, d + 0x3a + i * 12, 4);			/* the flags of the platform */
		mcopy(r + 0xc, d + 0x3a + i * 12 + 4, 6);		/* its code */
		clv_put(r + 0x14, arch);
		mcopy(r + 0x30, d + 0x2c, 10);				/* version, register flags, icon family */
		end = 0x3a + n * 12;
		if (len - end >= 6) mcopy(r + 6, d + end, 6);
	}
	mcopy(r + 0x3a, d + 0x1a, 6);		/* name */
	mcopy(r + 0x40, d + 0x26, 6);		/* icon */
	mcopy(r + 0x46, d + 0x20, 6);		/* info */
	return (1);
}

/* the resource fork format: header {data, map, data length, map length}; map + 24: offset of the type list {count - 1, {type, count - 1, references}},
 * reference {id, name, attributes, 24-bit data offset, handle}; data {u32 length, bytes} */
static void comp_resources(struct comp_domain *dom, u32 domain, u32 file, const u8 *f, u32 len)
{
	static const char *const types[] = { "thng", "thga" };
	u32 data, map, tl, ntypes, t, k;

	if (len < 16) return;
	data = rd32(f); map = rd32(f + 4);
	if (data > len || map > len || len - map < 30) return;
	tl = map + rd16(f + map + 24);
	if (tl > len - 2) return;
	ntypes = (rd16(f + tl) + 1) & 0xffff;
	for (k = 0; k < 2; k++) for (t = 0; t < ntypes && tl + 2 + (t + 1) * 8 <= len; t++) {
		const u8 *te = f + tl + 2 + t * 8;
		u32 count, ref, i;

		if (rd32(te) != rd32((const u8 *)types[k])) continue;
		count = rd16(te + 4) + 1; ref = tl + rd16(te + 6);
		for (i = 0; i < count && ref + (i + 1) * 12 <= len; i++) {
			const u8 *re = f + ref + i * 12;
			u32 at = data + (rd32(re + 4) & 0xffffff), n, a;

			if (at > len - 4 || (n = rd32(f + at)) > len - at - 4 || (re[4] & 1)) continue;
			for (a = 0; a < COMP_ARCHS; a++) {
				u8 rec[COMP_REC], *e;
				u32 j;

				for (j = 0; j < COMP_REC; j++) rec[j] = 0;
				if (!comp_record(rec, f + at + 4, n, k, a + 5)) continue;
				mcopy(rec + 4, re, 2);
				clv_put(rec + 0x18, (a + 5) << 20 | domain | file);
				if ((e = comp_grow(&dom->comps[a]))) mcopy(e, rec, COMP_REC);
			}
		}
	}
}

static void comp_bundle(struct comp_domain *dom, u32 domain, const char *path, const char *base)
{
	static char file[1024], ident[256];
	u8 *info, *rsrc, *e;
	long len, n;
	u32 at, i, done;
	cfref data, plist, k, v;

	ident[0] = 0;
	at = clv_cat(file, 0, path);
	clv_cat(file, at, "/Contents/Info.plist");
	if ((info = comp_read(file, &len))) {
		if ((data = CFDataCreate(0, info, len))) {
			if ((plist = CFPropertyListCreateWithData(0, data, 0, 0, 0))) {
				k = K("CFBundleIdentifier");
				v = CFGetTypeID(plist) == CFDictionaryGetTypeID() ? CFDictionaryGetValue(plist, k) : 0;
				if (v && CFGetTypeID(v) == CFStringGetTypeID() && !CFStringGetCString(v, ident, sizeof ident, UTF8)) ident[0] = 0;
				CFRelease(k);
				CFRelease(plist);
			}
			CFRelease(data);
		}
		free(info);
	}
	/* one file reference for every bundle, with resources or not */
	if (!(e = comp_grow(&dom->refs))) return;
	done = dom->refs.count - 1;
	clv_put(e, done);
	clv_put(e + 4, 1);
	n = (long)slen(path) + 1;
	clv_put(e + 8, (u32)n + 8);
	mcopy(e + 12, ident, slen(ident) + 1);
	clv_put(e + 0x10c, (u32)n + 8);
	mcopy(e + 0x110, "path", 4);
	mcopy(e + 0x114, path, (unsigned long)n);
	for (i = 0; i < 2; i++) {
		u32 a = clv_cat(file, clv_cat(file, at, "/Contents/Resources/"), i ? "Localized" : base);

		clv_cat(file, a, ".rsrc");
		if (!(rsrc = comp_read(file, &len))) continue;
		comp_resources(dom, domain, done, rsrc, (u32)len);
		free(rsrc);
	}
}

static void comp_directory(struct comp_domain *dom, u32 domain, const char *dir)
{
	static char names[128][256], path[1024];
	void *d = opendir(dir);
	u8 *e;
	u32 n = 0, i, j;

	if (!d) return;
	while ((e = readdir(d)) != 0 && n < 128) {
		const char *name = (const char *)e + 21;
		u32 len = (u32)slen(name);

		if (len <= 10 || len >= 256 || !streq(name + len - 10, ".component")) continue;
		for (i = 0; i < n; i++) {	/* in name order */
			const char *a = name, *b = names[i];

			while (*a && *a == *b) { a++; b++; }
			if ((u8)*a < (u8)*b) break;
		}
		for (j = n; j > i; j--) mcopy(names[j], names[j - 1], 256);
		mcopy(names[i], name, len + 1);
		n++;
	}
	closedir(d);
	for (i = 0; i < n; i++) {
		static char base[256];
		u32 len = (u32)slen(names[i]) - 10;

		mcopy(base, names[i], len); base[len] = 0;
		clv_cat(path, clv_cat(path, clv_cat(path, 0, dir), "/"), names[i]);
		comp_bundle(dom, domain, path, base);
	}
}

static void comp_scan(void)
{
	u32 d, a;

	for (d = 0; d < 3; d++) {
		for (a = 0; a < COMP_ARCHS; a++) comp_array(&comp_dom[d].comps[a], 64, COMP_REC);
		comp_array(&comp_dom[d].refs, 16, COMP_REF);
	}
	comp_array(&comp_dates, 3, 8);
	comp_directory(&comp_dom[0], 0x10000000, "/System/Library/Components");
	comp_directory(&comp_dom[1], 0x20000000, "/Library/Components");
	comp_scanned = 1;
}

/* GetData (command 2) and GetDataWithDomains (commands 0 and 1): command = (platform code - 5) << 28 | what */
static struct carr *comp_user_array(u32 uid, u32 arch, int which)	/* 0 when this user pushed nothing for the platform */
{
	int i;

	for (i = 0; i < COMP_USERS; i++)
		if (comp_users[i].used && comp_users[i].uid == uid) return (comp_users[i].a[arch][which].p ? &comp_users[i].a[arch][which] : 0);
	return (0);
}
/* ControlWithDomains command 3: the client's own arrays for one platform.  0, or -50 (another command, or arrays that do not hold what they say) */
static int comp_push(u32 uid, u32 command, const u8 *const p[3], const u32 len[3])
{
	static const u32 size[3] = { COMP_REC, COMP_REF, 8 };
	u32 arch = command >> 28;
	struct comp_user *u = 0;
	int i;

	if ((command & 0xfffffff) != 3 || arch >= COMP_ARCHS) return (-50);
	for (i = 0; i < 3; i++)
		if (!p[i] || len[i] < 16 || len[i] > (8 << 20) || rd32(p[i] + 12) != size[i] || rd32(p[i] + 4) > rd32(p[i] + 8) || rd32(p[i] + 8) > (len[i] - 16) / size[i]) return (-50);
	for (i = 0; i < COMP_USERS && !u; i++) if (comp_users[i].used && comp_users[i].uid == uid) u = &comp_users[i];
	for (i = 0; i < COMP_USERS && !u; i++) if (!comp_users[i].used) u = &comp_users[i];
	if (!u) return (-50);
	u->used = 1; u->uid = uid;
	for (i = 0; i < 3; i++) {
		struct carr *a = &u->a[arch][i];
		u32 room = rd32(p[i] + 8);
		u8 *n = malloc(16 + (unsigned long)room * size[i]);

		if (!n) return (-50);
		mcopy(n, p[i], 16 + (unsigned long)room * size[i]);
		if (a->p) free(a->p);
		a->p = n; a->count = rd32(n + 4); a->room = room; a->size = size[i];
	}
	return (0);
}
static struct carr *comp_select(u32 command, u32 domain, u32 uid)
{
	u32 a = command >> 28, what = command & 0xfffffff;

	if (a >= COMP_ARCHS || what > 1) return (0);
	if (domain == 2) { struct carr *v = comp_user_array(uid, a, (int)what); if (v) return (v); }
	return (what ? &comp_dom[domain].refs : &comp_dom[domain].comps[a]);
}
