/* CLVCacheable, the cacheable factory 3 of CarbonCore ("Carbon lazy values"; __CreateCarbonLazyValuesCacheable, ScanForGnomes, ProcessGnomes, processOneLazyValueDict,
 * CLVContext::getDatumArrayForKey in 26.7.2).  The frameworks whose Info.plist has a CarbonLazyValues dictionary { key: { name: string or number } } are collected
 * into one big-endian table:
 *   u32 keys; keys x { u32 key string, u32 offset of its values, u32 values }; u32 offset of the strings;
 *   values of 16 bytes { u32 path of the framework binary, u32 name, u32 type (0 string, 1 number), u32 string or number }; the strings (offset 0: "<<MISSING>>").
 * Included by coreservicesd.c. */
extern void *opendir(const char *path) __asm("_opendir$INODE64");
extern u8 *readdir(void *dir) __asm("_readdir$INODE64");		/* struct dirent: the name at +21 */
extern int closedir(void *dir);
extern long read(int fd, void *buf, unsigned long n);
extern int close(int fd);
extern int fstat(int fd, void *st) __asm("_fstat$INODE64");		/* struct stat: mode at +4 (u16), size at +0x60 */
extern char *realpath(const char *path, char *out) __asm("_realpath$DARWIN_EXTSN");
extern void *malloc(unsigned long n);
extern void free(void *p);
extern cfref CFDataCreate(cfref alloc, const u8 *p, long n);
extern cfref CFPropertyListCreateWithData(cfref alloc, cfref data, unsigned long options, long *format, cfref *err);
extern long CFDictionaryGetCount(cfref d);
extern void CFDictionaryGetKeysAndValues(cfref d, const void **keys, const void **values);
extern u64 CFDictionaryGetTypeID(void);
extern u8 CFNumberGetValue(cfref n, long type, void *v);

#define CLV_HANDLE 3
#define CLV_KEYS 256
#define CLV_VALUES 4096
#define CLV_POOL 0x40000
#define CLV_DICT 512
static struct clv_val { u32 key, path, name, type, value; } clv_vals[CLV_VALUES];
static u32 clv_keys[CLV_KEYS], clv_nkeys, clv_nvals, clv_npool;
static char clv_pool[CLV_POOL];
static u8 *clv_table; static u32 clv_size;

static u32 clv_intern(const char *s)	/* ConstantPool::internString: each string once, NUL-terminated, named by its offset */
{
	u32 at = 0, n = (u32)slen(s) + 1;

	while (at < clv_npool) {
		if (streq(clv_pool + at, s)) return (at);
		at += (u32)slen(clv_pool + at) + 1;
	}
	if (clv_npool + n > CLV_POOL) return (0);
	mcopy(clv_pool + clv_npool, s, n);
	clv_npool += n;
	return (at);
}
static u32 clv_key(const char *s)
{
	u32 i;

	for (i = 0; i < clv_nkeys; i++) if (streq(clv_pool + clv_keys[i], s)) return (i);
	if (clv_nkeys == CLV_KEYS) return (CLV_KEYS);
	clv_keys[clv_nkeys] = clv_intern(s);
	return (clv_nkeys++);
}
static void clv_values(u32 path, cfref key, cfref dict)
{
	static char s[1024];
	const void *k[CLV_DICT], *v[CLV_DICT];
	long i, n;
	u32 kx;

	if (CFGetTypeID(key) != CFStringGetTypeID() || !CFStringGetCString(key, s, sizeof s, UTF8)) return;
	kx = clv_key(s);
	if (kx == CLV_KEYS || CFGetTypeID(dict) != CFDictionaryGetTypeID() || (n = CFDictionaryGetCount(dict)) > CLV_DICT) return;
	CFDictionaryGetKeysAndValues(dict, k, v);
	for (i = 0; i < n && clv_nvals < CLV_VALUES; i++) {
		struct clv_val *e = &clv_vals[clv_nvals];
		long num = 0;

		if (CFGetTypeID(k[i]) != CFStringGetTypeID()) continue;
		e->key = kx; e->path = path;
		e->name = CFStringGetCString(k[i], s, sizeof s, UTF8) ? clv_intern(s) : 0;
		if (CFGetTypeID(v[i]) == CFStringGetTypeID()) {
			e->type = 0;
			e->value = CFStringGetCString(v[i], s, sizeof s, UTF8) ? clv_intern(s) : 0;
		} else if (CFGetTypeID(v[i]) == CFNumberGetTypeID() && CFNumberGetValue(v[i], 4 /* SInt64 */, &num) && num >= 0 && !(num >> 32)) {
			e->type = 1; e->value = (u32)num;
		} else continue;		/* Apple's stops the process on any other value */
		clv_nvals++;
	}
}
static int clv_has(const char *s, const char *what)
{
	for (; *s; s++) { u32 i = 0; while (what[i] && s[i] == what[i]) i++; if (!what[i]) return (1); }
	return (0);
}
static void clv_plist(const char *file, const char *binary)
{
	u8 st[144];
	char *buf;
	long size, n, got = 0;
	int fd = open(file, 0);
	cfref data, plist, lazy, k;

	if (fd < 0) return;
	if (fstat(fd, st) || (*(u16 *)(st + 4) & 0xf000) != 0x8000 || (size = *(long *)(st + 0x60)) <= 0 || !(buf = malloc((unsigned long)size + 1))) { close(fd); return; }
	while (got < size && (n = read(fd, buf + got, (unsigned long)(size - got))) > 0) got += n;
	close(fd);
	buf[got] = 0;
	if (got > 0 && clv_has(buf, "CarbonLazyValues") && (data = CFDataCreate(0, (const u8 *)buf, got))) {
		if ((plist = CFPropertyListCreateWithData(0, data, 0, 0, 0))) {
			k = K("CarbonLazyValues");
			lazy = CFGetTypeID(plist) == CFDictionaryGetTypeID() ? CFDictionaryGetValue(plist, k) : 0;
			CFRelease(k);
			if (lazy && CFGetTypeID(lazy) == CFDictionaryGetTypeID() && (n = CFDictionaryGetCount(lazy)) <= CLV_DICT) {
				const void *keys[CLV_DICT], *values[CLV_DICT];
				u32 path = clv_intern(binary), i;

				CFDictionaryGetKeysAndValues(lazy, keys, values);
				for (i = 0; i < (u32)n; i++) clv_values(path, keys[i], values[i]);
			}
			CFRelease(plist);
		}
		CFRelease(data);
	}
	free(buf);
}
static u32 clv_cat(char *d, u32 at, const char *s) { while (*s && at < 1022) d[at++] = *s++; d[at] = 0; return (at); }
static void clv_directory(const char *dir, const char *const *suffix)
{
	void *d = opendir(dir);
	u8 *e;

	if (!d) return;
	while ((e = readdir(d)) != 0) {
		const char *name = (const char *)e + 21;
		static char path[1024], file[1024], binary[1024], base[256];
		u32 len = (u32)slen(name), at, i;

		if (len < 10 || len >= sizeof base || !streq(name + len - 10, ".framework")) continue;
		mcopy(base, name, len - 10); base[len - 10] = 0;
		at = clv_cat(path, clv_cat(path, 0, dir), name);
		for (i = 0; suffix[i]; i++) {
			mcopy(file, path, at + 1);
			clv_cat(file, at, suffix[i]);
			{ int fd = open(file, 0); if (fd < 0) continue; close(fd); }
			{	/* the binary <framework>/<name>, resolved (it is in the shared cache: realpath stops at the missing file and leaves the path) */
				static char link[1024], res[1024];

				clv_cat(link, clv_cat(link, clv_cat(link, 0, path), "/"), base);
				res[0] = 0;
				realpath(link, res);
				mcopy(binary, res, slen(res) + 1);
			}
			clv_plist(file, binary);
		}
	}
	closedir(d);
}
static u8 *clv_put(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; return (p + 4); }
static void clv_scan(void)
{
	static const char *const current[] = { "/Versions/Current/Resources/Info.plist", "/Versions/Current/Resources/Info-macos.plist", 0 };
	static const char *const versionA[] = { "/Versions/A/Resources/Info.plist", 0 };
	u32 i, k, at, total;
	u8 *p;

	if (clv_table) free(clv_table);
	clv_table = 0; clv_size = 0; clv_nkeys = clv_nvals = clv_npool = 0;
	clv_intern("<<MISSING>>");
	clv_directory("/System/Library/Frameworks/", current);
	clv_directory("/System/Library/Frameworks/Carbon.framework/Versions/A/Frameworks/", versionA);
	clv_directory("/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/", versionA);
	clv_directory("/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/", versionA);
	at = clv_nkeys ? clv_nkeys * 12 + 8 : 8;
	total = at + clv_nvals * 16 + clv_npool;
	if (!(clv_table = malloc(total))) return;
	p = clv_put(clv_table, clv_nkeys);
	for (k = 0; k < clv_nkeys; k++) {
		u32 n = 0;

		for (i = 0; i < clv_nvals; i++) n += clv_vals[i].key == k;
		p = clv_put(clv_put(clv_put(p, clv_keys[k]), at), n);
		at += n * 16;
	}
	p = clv_put(p, at);
	for (k = 0; k < clv_nkeys; k++)
		for (i = 0; i < clv_nvals; i++)
			if (clv_vals[i].key == k) p = clv_put(clv_put(clv_put(clv_put(p, clv_vals[i].path), clv_vals[i].name), clv_vals[i].type), clv_vals[i].value);
	mcopy(p, clv_pool, clv_npool);
	clv_size = total;
}
