/* mdworker of pearOS: the Spotlight importer worker, on Apple's protocol (mdwire.h): it takes the place of the Mac's mdworker_shared behind the service
 * com.apple.mdworker.shared, so it serves Apple's mds as well as ours.  It runs one .mdimporter CFPlugIn (the public interface of Importer.h: type
 * 8B08C4BF-415B-11D8-B3F9-0003936726FC, interface 6EBC27C4-899C-11D8-84AE-0003936726FC, or the URL one 13F60F02-3622-4F35-9891-EC10E6CD08F8), in a process of its
 * own so that an importer that crashes or hangs does not take the server with it.
 * Usage: mdworker -s NAME -c MDSImporterWorker -m SERVICE   (the job com.apple.mdworker.shared)        mdworker -t BUNDLE UTI FILE   prints what an importer says (a test) */
typedef unsigned int u32; typedef unsigned long u64; typedef unsigned char u8; typedef unsigned short u16; typedef int i32; typedef long i64;
#define NULL ((void *)0)
extern long write(int, const void *, unsigned long);
extern void *malloc(unsigned long); extern void *calloc(unsigned long, unsigned long); extern void *realloc(void *, unsigned long); extern void free(void *);
extern void *memcpy(void *, const void *, unsigned long); extern void *memset(void *, int, unsigned long); extern int memcmp(const void *, const void *, unsigned long);
extern unsigned long strlen(const char *); extern int strcmp(const char *, const char *); extern int snprintf(char *, unsigned long, const char *, ...);
extern unsigned int alarm(unsigned int); extern void _exit(int); extern char *getenv(const char *); extern unsigned long confstr(int, char *, unsigned long); extern int mkdir(const char *, int);
extern u32 bootstrap_port, mach_task_self_; extern int bootstrap_look_up(u32, const char *, u32 *); extern int bootstrap_check_in(u32, const char *, u32 *);
extern int mach_msg(void *, int, u32, u32, u32, u32, u32); extern int mach_port_allocate(u32, u32, u32 *); extern int vm_deallocate(u32, u64, u64);

#include "mdplist.h"
#include "mdwire.h"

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
extern CFT CFURLCreateFromFileSystemRepresentation(CFT, const u8 *, long, unsigned char); extern unsigned char CFURLCopyResourcePropertyForKey(CFT, CFT, void *, void *); extern const CFT kCFURLTypeIdentifierKey;
extern CFT CFBundleCreate(CFT, CFT); extern CFT CFBundleGetInfoDictionary(CFT); extern unsigned char CFBundleLoadExecutable(CFT); extern void *CFBundleGetFunctionPointerForName(CFT, CFT);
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

static void out(const char *s) { write(2, s, strlen(s)); }
static void trace(const char *what, u64 v) { char t[200]; if (!getenv("MDW_TRACE")) return; snprintf(t, sizeof t, "mdworker: %s %lx\n", what, v); out(t); }
static CFT str(const char *s) { return CFStringCreateWithCString(NULL, s, UTF8); }
static char *cstr(CFT s) { long n = CFStringGetMaximumSizeForEncoding(CFStringGetLength(s), UTF8) + 1; char *p = malloc(n); if (!CFStringGetCString(s, p, n, UTF8)) p[0] = 0; return p; }

static importer_vtbl **load(const char *bundle, int *isurl) {
	CFT url, b, info, factories, keys[8], vals[8], name, type; long n; void *(*factory)(CFT, CFT); importer_vtbl **unknown = NULL, **self = NULL; *isurl = 0;
	url = CFURLCreateFromFileSystemRepresentation(NULL, (const u8 *)bundle, strlen(bundle), 1); b = url ? CFBundleCreate(NULL, url) : NULL;
	if (b && (info = CFBundleGetInfoDictionary(b)) && (factories = CFDictionaryGetValue(info, str("CFPlugInFactories"))) && (n = CFDictionaryGetCount(factories)) > 0 && n <= 8 && CFBundleLoadExecutable(b)) {
		CFDictionaryGetKeysAndValues(factories, keys, vals); name = vals[0];
		factory = CFBundleGetFunctionPointerForName(b, name); type = CFUUIDCreateFromString(NULL, str(IMPORTER_TYPE));
		if (factory) unknown = factory(NULL, type);
		if (unknown && *unknown && (*unknown)->QueryInterface(unknown, CFUUIDGetUUIDBytes(CFUUIDCreateFromString(NULL, str(IMPORTER_INTERFACE))), (void **)&self)) self = NULL;
		if (!self && unknown && *unknown) { *isurl = 1; if ((*unknown)->QueryInterface(unknown, CFUUIDGetUUIDBytes(CFUUIDCreateFromString(NULL, str(IMPORTER_URL_INTERFACE))), (void **)&self)) self = NULL; }
	}
	trace("importer interface", (u64)self);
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

#include "uti_gen.h"
/* the content type of a file, as Launch Services says */
static CFT type_of(const char *path) {
	CFT url = CFURLCreateFromFileSystemRepresentation(NULL, (const u8 *)path, strlen(path), 0), u = NULL; const char *dot = 0, *p; int i; if (url) CFURLCopyResourcePropertyForKey(url, kCFURLTypeIdentifierKey, &u, NULL); if (u) return u;
	for (p = path; *p; p++) if (*p == '.') dot = p + 1; else if (*p == '/') dot = 0;	/* no Launch Services database: the extension, by the table of the Mac's types (uti_gen.h, as mds) */
	for (i = 0; dot && i < UT_NEXT; i++) { const char *a = dot, *b = ut_ext[i].ext; while (*a && (*a | 32) == (*b | 32)) a++, b++; if (!*a && !*b) return str(ut_name[ut_ext[i].uti]); }
	return NULL;
}

/* (the item's bytes stay mapped until the answer is made: the container reads them in place) */
static node *import(importer_vtbl **self, int isurl, const char *path, CFT uti) {
	void *attrs; CFT p; if (!self || !uti) return NULL;
	attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	p = isurl ? CFURLCreateFromFileSystemRepresentation(NULL, (const u8 *)path, strlen(path), 0) : str(path);
	if (!attrs || !p) return NULL;
	{ unsigned char ok = (*self)->ImporterImportData(self, attrs, uti, p); trace("imported", ok); if (!ok) return NULL; }
	return convert(attrs, 0);
}

/* ---------- the protocol ---------- */
static void work(u32 server, const char *plugin) {
	importer_vtbl **self = NULL; int isurl = 0, loaded = 0; u32 reply = 0; static char tmp[1024], cache[1024];
	if (confstr(65537 /* _CS_DARWIN_USER_TEMP_DIR */, tmp, 900) && tmp[0]) snprintf(tmp + strlen(tmp), 100, "/com.apple.metadata.mdworker"); else snprintf(tmp, sizeof tmp, "/tmp/com.apple.metadata.mdworker");
	if (confstr(65538 /* _CS_DARWIN_USER_CACHE_DIR */, cache, 900) && cache[0]) snprintf(cache + strlen(cache), 100, "/com.apple.metadata.mdworker"); else snprintf(cache, sizeof cache, "%s", tmp);
	mkdir(tmp, 0700); mkdir(cache, 0700);
	if (mach_port_allocate(mach_task_self_, 1, &reply)) return;
	for (;;) {
		static u8 msg[4096]; mdw_head *h = (mdw_head *)msg; mdw_next_reply *r = (mdw_next_reply *)msg; u32 l1 = (u32)strlen(tmp) + 1, l2 = (u32)strlen(cache) + 1, o, n; void *pool, *c; CFT v; char path[1100]; u8 *blob = NULL; u32 blen = 0;
		/* 44000: NDR, two strings (offset 0, count, bytes padded to 4) */
		memset(msg, 0, sizeof msg); o = 24 + 8; *(u32 *)(msg + o + 4) = l1; memcpy(msg + o + 8, tmp, l1); o += 8 + ((l1 + 3) & ~3u); *(u32 *)(msg + o + 4) = l2; memcpy(msg + o + 8, cache, l2); o += 8 + ((l2 + 3) & ~3u);
		msg[24 + 4] = 1;	/* the NDR record of a little endian sender */
		h->bits = 0x1513; h->size = o; h->remote = server; h->local = reply; h->id = MDW_NEXT;
		if (mach_msg(msg, 1 | 2, o, sizeof msg, reply, 0, 0)) return;
		if (h->id != MDW_NEXT + 100 || !(h->bits & 0x80000000u) || h->size != sizeof *r) return;	/* the server went away or is done with us */
		if (!r->plist.size) return;
		u64 item = r->plist.address; u32 itemsize = r->plist.size; pool = objc_autoreleasePoolPush();
		c = mp.read(NULL, (const void *)r->plist.address, r->plist.size, 1, 0); v = c ? mp.copy(NULL, c, "/FILE_PATH") : NULL;
		if (!v || CFGetTypeID(v) != CFStringGetTypeID() || !CFStringGetCString(v, path, sizeof path, UTF8)) { objc_autoreleasePoolPop(pool); return; }
		alarm(30);	/* an importer that hangs ends the worker: the server starts another */
		if (!loaded) { self = load(plugin, &isurl); loaded = 1; }
		{ CFT uti = type_of(path); node *d = import(self, isurl, path, uti), *a = n_arr(), *all = d ? d : n_dict();
		  /* as Apple's worker: the answer holds what the server sent about the file (FSONLY_ATTRIBUTES) and, over it, what the importer set; Apple's mds stores exactly this */
		  CFT fs = mp.copy(NULL, c, "/FSONLY_ATTRIBUTES"); if (fs && CFGetTypeID(fs) == CFDictionaryGetTypeID()) { node *f = convert(fs, 0); int i, j;
			for (i = 0; f && i + 1 < f->nkid; i += 2) { for (j = 0; j + 1 < all->nkid && strcmp(all->kid[j]->s, f->kid[i]->s); j += 2) {} if (j + 1 >= all->nkid) put(all, f->kid[i]->s, f->kid[i + 1]); } }
		  add(a, n_null()); add(a, all); blob = plist_bytes(a, &blen);
		  alarm(0);
		  /* the report: what Apple's worker says about the import (the parts this worker knows) */
		  { void *rep = mp_dict(); mdw_result res; if (!rep) return;
		    if (d) { mp_key(rep, "PluginPathURL"); mp.addObject(rep, CFURLCreateFromFileSystemRepresentation(NULL, (const u8 *)plugin, strlen(plugin), 1), 0); }
		    if (uti) { mp_key(rep, "UtiTypeString"); mp.addObject(rep, uti, 0); }
		    mp_finish(rep); n = (u32)mp.length(rep);
		    memset(&res, 0, sizeof res); res.h.bits = 0x80000013; res.h.size = sizeof res; res.h.remote = server; res.h.id = MDW_RESULT; res.ndesc = 2; res.ndr[4] = 1;
		    res.attrs.address = (u64)blob; res.attrs.copy = 1; res.attrs.type = 1; res.attrs.size = blen; res.report.address = (u64)mp.bytes(rep); res.report.copy = 1; res.report.type = 1; res.report.size = n; res.nattrs = blen; res.nreport = n;
		    if (mach_msg(&res, 1, sizeof res, 0, 0, 0, 0)) return; } }
		free(blob); vm_deallocate(mach_task_self_, item, itemsize); objc_autoreleasePoolPop(pool);	/* the nodes of one answer are not freed one by one: the worker is replaced after a number of files (the server) */
	}
}

int main(int argc, char **argv) {
	if (argc == 5 && !strcmp(argv[1], "-t")) { int isurl, i; importer_vtbl **self = load(argv[2], &isurl); node *d = import(self, isurl, argv[4], str(argv[3])); if (!d) { out("nothing imported\n"); return 1; }
		for (i = 0; i + 1 < d->nkid; i += 2) { char t[1200]; node *v = d->kid[i + 1]; snprintf(t, sizeof t, "%s (type %d) %.900s\n", d->kid[i]->s, v->type, v->type == N_STR ? v->s : ""); out(t); }
		return 0; }
	const char *service = MDW_SERVICE; int i; for (i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "-m")) service = argv[i + 1];
	if (mp_load()) { out("mdworker: MetadataUtilities is not there\n"); return 1; }
	/* the check-in with the server, with Apple's own stub (Metadata.framework) as Apple's worker does it */
	{ void *md = dlopen("/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/Metadata.framework/Versions/A/Metadata", 2);
	  int (*checkin)(u32, int, int, void *, u32, u32 *, int) = md ? dlsym(md, "mdsClientCheckin") : NULL; u32 pub = 0, mine = 0;
	  if (!checkin || bootstrap_look_up(bootstrap_port, "com.apple.metadata.mds.legacy", &pub) || checkin(pub, 0, 9, NULL, 0, &mine, -1)) out("mdworker: could not check in with mds\n");
	  trace("checked in", mine); }
	{ u32 port = 0; static u32 buf[4096]; u8 *m = (u8 *)buf; mdw_head *h = (mdw_head *)m;
	  if (bootstrap_check_in(bootstrap_port, service, &port)) { out("mdworker: bootstrap_check_in failed\n"); return 1; }
	  for (;;) {
		u32 o, len, server, oolsize; u64 ool; char plugin[1100] = ""; void *c, *pool; CFT v;
		if (mach_msg(buf, 2, 0, sizeof buf, port, 0, 0)) return 0;
		if (h->id != MDW_START || !(h->bits & 0x80000000u) || h->size < 0x40 + 8 + 4 + 8 + 8) continue;
		/* 46000: two descriptors (the server's port, the settings plist), NDR, string, u32, string, string, u32 */
		server = *(u32 *)(m + 28); memcpy(&ool, m + 40, 8); oolsize = *(u32 *)(m + 52);
		o = 0x40; len = *(u32 *)(m + o + 4); o += 8 + ((len + 3) & ~3u); o += 4;	/* the sandbox profile's name, a number */
		if (o + 8 > h->size) continue; len = *(u32 *)(m + o + 4); o += 8 + ((len + 3) & ~3u);
		if (o + 8 > h->size) continue; len = *(u32 *)(m + o + 4); if (o + 8 + len > h->size) continue;	/* the plug-in's name */
		pool = objc_autoreleasePoolPush();
		c = mp.read(NULL, (const void *)ool, oolsize, 1, 0); v = c ? mp.copy(NULL, c, "/FILE_EXTENSION_FULL_PATHS") : NULL;
		if (v && CFGetTypeID(v) == CFArrayGetTypeID() && CFArrayGetCount(v) > 0) CFStringGetCString(CFArrayGetValueAtIndex(v, 0), plugin, sizeof plugin, UTF8);
		if (!plugin[0] && len > 1) snprintf(plugin, sizeof plugin, "/System/Library/Spotlight/%.*s", (int)len, (char *)(m + o + 8));
		objc_autoreleasePoolPop(pool);
		trace("import thread for a plug-in", oolsize);
		work(server, plugin);
		return 0;	/* one importer per process, as Apple's: launchd starts the next one on demand */
	  }
	}
}
