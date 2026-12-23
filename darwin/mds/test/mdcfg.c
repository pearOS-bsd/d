/* mdcfg: client of Apple's real Metadata.framework (private MDConfig SPI) -> prints what mds answers, deterministic and typed.
 * Build on a Mac:  cc -o mdcfg mdcfg.c -framework CoreFoundation
 * Usage: mdcfg attrs PATH | paths [FLAGS] | info PATH | decode FILE   (decode: print an md03 plist-bytes file with Apple's decoder)
 * The same binary runs against Apple's mds (Mac) and against ours (lab VM); the outputs are diffed (test/vm-run.sh). */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static void pr(CFTypeRef o, int ind);
static void pad(int n){ while (n--) fputs("  ", stdout); }
static int cmpstr(const void *a, const void *b){ return CFStringCompare(*(CFStringRef *)a, *(CFStringRef *)b, 0); }
static void pr(CFTypeRef o, int ind){
	CFTypeID t = CFGetTypeID(o); char buf[2048];
	if (t == CFStringGetTypeID()) { CFStringGetCString(o, buf, sizeof buf, kCFStringEncodingUTF8); printf("string \"%s\"\n", buf); }
	else if (t == CFBooleanGetTypeID()) printf("bool %s\n", CFBooleanGetValue(o) ? "true" : "false");
	else if (t == CFNumberGetTypeID()) { long long v; double d; if (CFNumberIsFloatType(o)) { CFNumberGetValue(o, kCFNumberDoubleType, &d); printf("double %g\n", d); } else { CFNumberGetValue(o, kCFNumberLongLongType, &v); printf("int %lld\n", v); } }
	else if (t == CFUUIDGetTypeID()) printf("uuid\n");
	else if (t == CFDataGetTypeID()) printf("data %ld bytes\n", (long)CFDataGetLength(o));
	else if (t == CFDateGetTypeID()) printf("date\n");
	else if (t == CFArrayGetTypeID()) { CFIndex n = CFArrayGetCount(o); printf("array %ld\n", (long)n); for (CFIndex i = 0; i < n; i++) { pad(ind + 1); printf("[%ld] ", (long)i); pr(CFArrayGetValueAtIndex(o, i), ind + 1); } }
	else if (t == CFDictionaryGetTypeID()) { CFIndex n = CFDictionaryGetCount(o); CFStringRef *k = malloc(n * sizeof *k); const void **v = malloc(n * sizeof *v); CFDictionaryGetKeysAndValues(o, (const void **)k, v);
		qsort(k, n, sizeof *k, cmpstr); printf("dict %ld\n", (long)n);
		for (CFIndex i = 0; i < n; i++) { CFStringGetCString(k[i], buf, sizeof buf, kCFStringEncodingUTF8); pad(ind + 1); printf("%s = ", buf); pr(CFDictionaryGetValue(o, k[i]), ind + 1); } }
	else printf("other type %ld\n", (long)t);
}
typedef void *(*cr_t)(CFAllocatorRef, const void *, unsigned, int); typedef CFTypeRef (*cp_t)(void *, long);
int main(int argc, char **argv){
	void *h = dlopen("/System/Library/Frameworks/CoreServices.framework/Frameworks/Metadata.framework/Metadata", RTLD_NOW);
	if (!h || argc < 2) { fprintf(stderr, "usage: mdcfg attrs PATH | paths [FLAGS] | info PATH\n"); return 2; }
	CFTypeRef r = NULL;
	if (!strcmp(argv[1], "decode") && argc > 2) { FILE *f = fopen(argv[2], "rb"); static unsigned char b[1 << 20]; unsigned n = f ? fread(b, 1, sizeof b, f) : 0; cr_t cr = dlsym(h, "_MDPlistBytesCreate"); cp_t cp = dlsym(h, "_MDPlistBytesCopyPlistAtIndex"); void *pb = cr(0, b, n, 0); if (!pb) return 1; for (long i = 0; (r = cp(pb, i)); i++) { printf("plist %ld: ", i); pr(r, 0); } return 0; }
	if (!strcmp(argv[1], "attrs") || !strcmp(argv[1], "info")) {
		CFTypeRef (*f)(CFStringRef) = dlsym(h, !strcmp(argv[1], "attrs") ? "_MDConfigCopyStoreAttributes" : "_MDConfigCopyStoreInformation");
		if (!f || argc < 3) return 2;
		CFStringRef p = CFStringCreateWithCString(0, argv[2], kCFStringEncodingUTF8); r = f(p);
	} else if (!strcmp(argv[1], "paths")) {
		CFTypeRef (*g)(int) = dlsym(h, "_MDConfigCopyStorePaths"); if (!g) return 2; r = g(argc > 2 ? atoi(argv[2]) : 0);
	}
	if (!r) { printf("NULL\n"); return 1; }
	pr(r, 0); return 0;
}
