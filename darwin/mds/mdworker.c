/* mdworker of pearOS: runs the Spotlight importers (the .mdimporter CFPlugIns of /System/Library/Spotlight, the owner's Mac files) for mds, in a process of its own so that
 * an importer that crashes or hangs does not take the server with it.  The plug-in interface is Apple's public one (Importer.h: MDImporterInterfaceStruct, type
 * 8B08C4BF-415B-11D8-B3F9-0003936726FC, interface 6EBC27C4-899C-11D8-84AE-0003936726FC, or the URL one 13F60F02-3622-4F35-9891-EC10E6CD08F8); the attributes an importer sets come back to mds as one md03 plist.
 * The pipe between the two is private to pearOS (no Apple program talks to it): requests on stdin are u32 length + "path\0content type\0bundle path\0", answers on
 * stdout are u32 length + md03 bytes (length 0: nothing was imported).
 * Usage: mdworker        (started by mds)        mdworker -t BUNDLE UTI FILE   prints the attribute names and types (a test) */
typedef unsigned int u32; typedef unsigned long u64; typedef unsigned char u8; typedef unsigned short u16; typedef int i32; typedef long i64;
#define NULL ((void *)0)
extern long read(int, void *, unsigned long); extern long write(int, const void *, unsigned long);
extern void *malloc(unsigned long); extern void *calloc(unsigned long, unsigned long); extern void *realloc(void *, unsigned long); extern void free(void *);
extern void *memcpy(void *, const void *, unsigned long); extern void *memset(void *, int, unsigned long); extern int memcmp(const void *, const void *, unsigned long);
extern unsigned long strlen(const char *); extern int strcmp(const char *, const char *); extern int snprintf(char *, unsigned long, const char *, ...);
extern char *getenv(const char *);
static void trace(const char *what, u64 v) { char t[200]; int n; if (!getenv("MDW_TRACE")) return; n = snprintf(t, sizeof t, "mdworker: %s %lx\n", what, v); write(2, t, n); }
extern unsigned int alarm(unsigned int); extern void _exit(int); extern int dup(int); extern int dup2(int, int);

#include "mdplist.h"

/* CoreFoundation */
typedef const void *CFT;
extern CFT CFStringCreateWithCString(CFT, const char *, u32); extern unsigned char CFStringGetCString(CFT, char *, long, u32); extern long CFStringGetLength(CFT); extern long CFStringGetMaximumSizeForEncoding(long, u32);
extern unsigned long CFGetTypeID(CFT); extern unsigned long CFStringGetTypeID(void); extern unsigned long CFDictionaryGetTypeID(void); extern unsigned long CFArrayGetTypeID(void); extern unsigned long CFNumberGetTypeID(void);
extern unsigned long CFBooleanGetTypeID(void); extern unsigned long CFDateGetTypeID(void); extern unsigned long CFDataGetTypeID(void);
extern long CFDictionaryGetCount(CFT); extern void CFDictionaryGetKeysAndValues(CFT, const void **, const void **); extern CFT CFDictionaryGetValue(CFT, CFT);
extern void *CFDictionaryCreateMutable(CFT, long, const void *, const void *); extern const char kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks;
extern long CFArrayGetCount(CFT); extern CFT CFArrayGetValueAtIndex(CFT, long);
extern unsigned char CFNumberIsFloatType(CFT); extern unsigned char CFNumberGetValue(CFT, long, void *); extern unsigned char CFBooleanGetValue(CFT); extern double CFDateGetAbsoluteTime(CFT);
extern long CFDataGetLength(CFT); extern const u8 *CFDataGetBytePtr(CFT);
extern CFT CFURLCreateFromFileSystemRepresentation(CFT, const u8 *, long, unsigned char); extern CFT CFBundleCreate(CFT, CFT); extern CFT CFBundleGetInfoDictionary(CFT);
extern unsigned char CFBundleLoadExecutable(CFT); extern void *CFBundleGetFunctionPointerForName(CFT, CFT);
typedef struct { u8 b[16]; } uuidbytes;
extern CFT CFUUIDCreateFromString(CFT, CFT); extern uuidbytes CFUUIDGetUUIDBytes(CFT);
extern void CFRelease(CFT); extern void *objc_autoreleasePoolPush(void); extern void objc_autoreleasePoolPop(void *);
#define UTF8 0x08000100u

#define IMPORTER_TYPE "8B08C4BF-415B-11D8-B3F9-0003936726FC"
#define IMPORTER_INTERFACE "6EBC27C4-899C-11D8-84AE-0003936726FC"
#define IMPORTER_URL_INTERFACE "13F60F02-3622-4F35-9891-EC10E6CD08F8"	/* the same table, the file as a CFURL */
typedef struct importer_vtbl {
	void *reserved;
	i32 (*QueryInterface)(void *, uuidbytes, void **);
	u32 (*AddRef)(void *);
	u32 (*Release)(void *);
	unsigned char (*ImporterImportData)(void *, void *attributes, CFT contentTypeUTI, CFT pathToFile);
} importer_vtbl;

static CFT str(const char *s) { return CFStringCreateWithCString(NULL, s, UTF8); }
static char *cstr(CFT s) { long n = CFStringGetMaximumSizeForEncoding(CFStringGetLength(s), UTF8) + 1; char *p = malloc(n); if (!CFStringGetCString(s, p, n, UTF8)) p[0] = 0; return p; }

/* the loaded importers: one instance per bundle for the life of the worker */
#define NIMP 32
static struct { char path[512]; importer_vtbl **self; int url; } imps[NIMP]; static int nimp;
static importer_vtbl **load(const char *bundle, int *isurl) {
	int i; CFT url, b, info, factories, keys[8], vals[8], name, type; long n; void *(*factory)(CFT, CFT); importer_vtbl **unknown = NULL, **self = NULL;
	int u = 0; for (i = 0; i < nimp; i++) if (!strcmp(imps[i].path, bundle)) { *isurl = imps[i].url; return imps[i].self; }
	if (nimp == NIMP || strlen(bundle) >= sizeof imps[0].path) return NULL;
	url = CFURLCreateFromFileSystemRepresentation(NULL, (const u8 *)bundle, strlen(bundle), 1); b = url ? CFBundleCreate(NULL, url) : NULL;
	if (b && (info = CFBundleGetInfoDictionary(b)) && (factories = CFDictionaryGetValue(info, str("CFPlugInFactories"))) && (n = CFDictionaryGetCount(factories)) > 0 && n <= 8 && CFBundleLoadExecutable(b)) {
		trace("bundle loaded", (u64)b); CFDictionaryGetKeysAndValues(factories, keys, vals); name = vals[0];
		factory = CFBundleGetFunctionPointerForName(b, name); type = CFUUIDCreateFromString(NULL, str(IMPORTER_TYPE));
		trace("factory", (u64)factory); if (factory) unknown = factory(NULL, type); trace("instance", (u64)unknown);
		if (unknown && *unknown && (*unknown)->QueryInterface(unknown, CFUUIDGetUUIDBytes(CFUUIDCreateFromString(NULL, str(IMPORTER_INTERFACE))), (void **)&self)) self = NULL;
		if (!self && unknown && *unknown) { u = 1; if ((*unknown)->QueryInterface(unknown, CFUUIDGetUUIDBytes(CFUUIDCreateFromString(NULL, str(IMPORTER_URL_INTERFACE))), (void **)&self)) self = NULL; }
	}
	trace("interface", (u64)self); memcpy(imps[nimp].path, bundle, strlen(bundle) + 1); imps[nimp].self = self; imps[nimp].url = u; *isurl = u; nimp++;
	return self;
}

static node *convert(CFT v, int depth) {
	unsigned long t = CFGetTypeID(v);
	if (t == CFStringGetTypeID()) return n_str(cstr(v));
	if (t == CFBooleanGetTypeID()) return n_bool(CFBooleanGetValue(v));
	if (t == CFNumberGetTypeID()) { if (CFNumberIsFloatType(v)) { double d = 0; CFNumberGetValue(v, 13 /* kCFNumberDoubleType */, &d); return n_dbl(d); } i64 x = 0; CFNumberGetValue(v, 4 /* kCFNumberSInt64Type */, &x); return n_int(x); }
	if (t == CFDateGetTypeID()) return n_date(CFDateGetAbsoluteTime(v));
	if (t == CFDataGetTypeID()) return n_data(CFDataGetBytePtr(v), (u32)CFDataGetLength(v));
	if (t == CFArrayGetTypeID() && depth < 8) { long i, n = CFArrayGetCount(v); node *a = n_arr(); for (i = 0; i < n; i++) { node *c = convert(CFArrayGetValueAtIndex(v, i), depth + 1); if (c) add(a, c); } return a; }
	if (t == CFDictionaryGetTypeID() && depth < 8) { long i, n = CFDictionaryGetCount(v); const void **k = calloc(n + 1, sizeof *k), **w = calloc(n + 1, sizeof *w); node *d = n_dict(); CFDictionaryGetKeysAndValues(v, k, w);
		for (i = 0; i < n; i++) { node *c; if (CFGetTypeID(k[i]) != CFStringGetTypeID() || !(c = convert(w[i], depth + 1))) continue; put(d, cstr(k[i]), c); } return d; }
	return NULL;
}

static node *import(const char *path, const char *uti, const char *bundle) {
	int isurl = 0; importer_vtbl **self = load(bundle, &isurl); void *attrs; CFT p, u; if (!self) return NULL;
	attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); p = isurl ? CFURLCreateFromFileSystemRepresentation(NULL, (const u8 *)path, strlen(path), 0) : str(path); u = str(uti);
	if (!attrs || !p || !u) return NULL;
	{ unsigned char ok = (*self)->ImporterImportData(self, attrs, u, p); trace("import", ok); trace("attributes", CFDictionaryGetCount(attrs)); if (!ok) return NULL; }
	return convert(attrs, 0);
}

static int readn(int fd, void *b, u32 n) { u8 *p = b; while (n) { long r = read(fd, p, n); if (r <= 0) return -1; p += r; n -= (u32)r; } return 0; }
static void writen(int fd, const void *b, u32 n) { const u8 *p = b; while (n) { long r = write(fd, p, n); if (r <= 0) _exit(1); p += r; n -= (u32)r; } }

int main(int argc, char **argv) {
	if (argc == 5 && !strcmp(argv[1], "-t")) { node *d = import(argv[4], argv[3], argv[2]); int i; if (!d) { writen(1, "nothing imported\n", 17); return 1; }
		for (i = 0; i + 1 < d->nkid; i += 2) { char t[1200]; node *v = d->kid[i + 1]; int n = snprintf(t, sizeof t, "%s (type %d) %.900s\n", d->kid[i]->s, v->type, v->type == N_STR ? v->s : ""); writen(1, t, n < (int)sizeof t ? n : (int)sizeof t - 1); }
		return 0; }
	int out = dup(1); dup2(2, 1);	/* what an importer prints must not get into the answers */
	for (;;) {
		u32 n, len = 0; char *req, *uti, *bundle; u8 *blob = NULL; void *pool;
		if (readn(0, &n, 4) || n < 4 || n > 8192) return 0;
		req = calloc(1, n + 2); if (readn(0, req, n)) return 0;
		uti = req + strlen(req) + 1; bundle = uti < req + n ? uti + strlen(uti) + 1 : req + n;
		alarm(30);	/* an importer that hangs ends the worker: mds starts another */
		pool = objc_autoreleasePoolPush();
		{ node *d = bundle < req + n ? import(req, uti, bundle) : NULL; if (d) blob = plist_bytes(d, &len); }
		objc_autoreleasePoolPop(pool);
		alarm(0);
		writen(out, &len, 4); if (len) writen(out, blob, len);
		free(blob); free(req);	/* the nodes of one answer are not freed one by one: the worker is replaced after a number of files (mds) */
	}
}
