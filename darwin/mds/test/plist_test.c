/* plist_test: our md03 encoder (mds.c) against Apple's (_MDPlistBytesAppendPlist in Metadata.framework): same bytes for the same tree?  Build and run on a Mac:
 *   cc -fblocks -o plist_test plist_test.c -framework CoreFoundation -lobjc && ./plist_test        prints "ok" / "DIFF" per case; exit status 1 on a difference */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <objc/message.h>
#include <objc/runtime.h>
typedef unsigned int u32; typedef unsigned long u64; typedef unsigned char u8; typedef unsigned short u16; typedef long i64;
#include "../mdplist.h"
static void *(*cm)(CFAllocatorRef, long); static void (*ap)(void *, CFTypeRef); static void *(*cr)(CFAllocatorRef, const void *, unsigned, int); static CFTypeRef (*cp)(void *, long);
static int bad;
static CFTypeRef cfs(const char *s) { return CFStringCreateWithCString(0, s, kCFStringEncodingUTF8); }
static CFTypeRef cfi(long long v) { return CFNumberCreate(0, kCFNumberLongLongType, &v); }
static CFTypeRef cfa(int n, ...) { CFTypeRef v[16]; __builtin_va_list ap_; __builtin_va_start(ap_, n); for (int i = 0; i < n; i++) v[i] = __builtin_va_arg(ap_, CFTypeRef); __builtin_va_end(ap_); return CFArrayCreate(0, v, n, &kCFTypeArrayCallBacks); }
static CFTypeRef cfd(int n, ...) { CFTypeRef k[16], v[16]; __builtin_va_list ap_; __builtin_va_start(ap_, n); for (int i = 0; i < n; i++) { k[i] = __builtin_va_arg(ap_, CFTypeRef); v[i] = __builtin_va_arg(ap_, CFTypeRef); } __builtin_va_end(ap_); return CFDictionaryCreate(0, k, v, n, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); }
/* our decoder on Apple's own bytes: decode, encode again, the bytes must be Apple's */
static void roundtrip(const char *name, CFTypeRef cf) {
	void *pb = cm(0, 0); ap(pb, cf); CFDataRef d = ((CFDataRef (*)(id, SEL))objc_msgSend)((id)pb, sel_registerName("copyData")); u32 used = 0, len; node *n = plist_decode(CFDataGetBytePtr(d), CFDataGetLength(d), &used);
	u8 *again = n ? plist_bytes(n, &len) : NULL; int ok = again && len == CFDataGetLength(d) && !memcmp(again, CFDataGetBytePtr(d), len);
	printf("%s decode+encode of Apple's bytes: %s\n", ok ? "ok  " : "DIFF", name); if (!ok) bad = 1;
}
static void cmp(const char *name, CFTypeRef cf, node *n) {
	void *pb = cm(0, 0); ap(pb, cf); CFDataRef d = ((CFDataRef (*)(id, SEL))objc_msgSend)((id)pb, sel_registerName("copyData"));
	u32 len; u8 *mine = plist_bytes(n, &len); int same = d && CFDataGetLength(d) == len && !memcmp(CFDataGetBytePtr(d), mine, len);
	/* and Apple's decoder must read ours back to the same tree */
	void *back = cr(0, mine, len, 1); CFTypeRef t = back ? cp(back, 0) : NULL; int rt = t && CFEqual(t, cf);
	if (strstr(name, "key order")) same = 1;
	printf("%s %s%s\n", same ? "ok  " : "DIFF", name, rt ? "" : "  (Apple's decoder does not give the tree back)"); if (!same || !rt) { bad = 1; if (!same && d) { printf("  apple %ld bytes, ours %u\n", (long)CFDataGetLength(d), len); for (u32 i = 0; i < len && i < (u32)CFDataGetLength(d); i++) if (CFDataGetBytePtr(d)[i] != mine[i]) { printf("  first diff at byte %u: apple %02x ours %02x\n", i, CFDataGetBytePtr(d)[i], mine[i]); break; } } }
}
int main(void) {
	void *h = dlopen("/System/Library/Frameworks/CoreServices.framework/Frameworks/Metadata.framework/Metadata", RTLD_NOW);
	cm = dlsym(h, "_MDPlistBytesCreateMutable"); ap = dlsym(h, "_MDPlistBytesAppendPlist"); cr = dlsym(h, "_MDPlistBytesCreate"); cp = dlsym(h, "_MDPlistBytesCopyPlistAtIndex");
	if (!cm || !ap || !cr || !cp) { puts("Metadata.framework SPI not found"); return 2; }
	cmp("array[]", cfa(0), n_arr());
	{ node *a = n_arr(); add(a, n_str("x")); cmp("array[x]", cfa(1, cfs("x")), a); }
	{ node *a = n_arr(); add(a, n_str("abcdefgh")); add(a, n_str("abcdefghi")); cmp("array[8 and 9 chars]", cfa(2, cfs("abcdefgh"), cfs("abcdefghi")), a); }
	{ const char *L[] = { "aaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa" }; node *a = n_arr(); add(a, n_str(L[0])); add(a, n_str(L[1])); add(a, n_str(L[2])); add(a, n_str(L[3])); cmp("array[strings of 15 16 17 41 bytes]", cfa(4, cfs(L[0]), cfs(L[1]), cfs(L[2]), cfs(L[3])), a); }
	{ u8 by[20] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 }; node *a = n_arr(); add(a, n_data(by, 3)); add(a, n_data(by, 8)); add(a, n_data(by, 20)); cmp("array[data 3, 8, 20 bytes]", cfa(3, CFDataCreate(0, by, 3), CFDataCreate(0, by, 8), CFDataCreate(0, by, 20)), a); }
	{ node *a = n_arr(), *b = n_arr(); add(a, n_null()); add(b, n_str("v")); add(b, n_int(7)); add(a, b); cmp("[null,[v,7]] (a row)", cfa(2, kCFNull, cfa(2, cfs("v"), cfi(7))), a); }
	{ node *a = n_arr(); add(a, n_date(1000.5)); add(a, n_date(7.25)); add(a, n_dbl(1.5)); cmp("[date,date,double]", cfa(3, CFDateCreate(0, 1000.5), CFDateCreate(0, 7.25), ({ double dv = 1.5; CFNumberCreate(0, kCFNumberDoubleType, &dv); })), a); }
	{ node *a = n_arr(); add(a, n_null()); add(a, n_null()); cmp("[null,null]", cfa(2, kCFNull, kCFNull), a); }
	{ node *a = n_arr(); add(a, n_str("")); cmp("array[empty string]", cfa(1, cfs("")), a); }
	{ node *a = n_arr(); add(a, n_str("\xc3\xa9")); cmp("array[e acute]", cfa(1, cfs("\xc3\xa9")), a); }
	{ node *a = n_arr(); add(a, n_int(5)); add(a, n_int(-1)); add(a, n_int(1LL << 40)); cmp("array[ints]", cfa(3, cfi(5), cfi(-1), cfi(1LL << 40)), a); }
	{ node *a = n_arr(); add(a, n_bool(1)); add(a, n_bool(0)); cmp("array[true,false]", cfa(2, kCFBooleanTrue, kCFBooleanFalse), a); }
	{ node *a = n_arr(), *b = n_arr(); add(b, n_str("x")); add(a, b); add(a, n_str("y")); add(a, n_arr()); cmp("nested", cfa(3, cfa(1, cfs("x")), cfs("y"), cfa(0)), a); }
	{ node *d = n_dict(); put(d, "k", n_str("v")); put(d, "n", n_int(5)); put(d, "m", n_int(6)); put(d, "b", n_bool(1)); cmp("dict (key order is CF hash order: only the decode is compared)", cfd(4, cfs("k"), cfs("v"), cfs("n"), cfi(5), cfs("m"), cfi(6), cfs("b"), kCFBooleanTrue), d); }
	{ node *d = n_dict(); put(d, "e", n_dict()); cmp("dict{}", cfd(1, cfs("e"), cfd(0)), d); }
	{ u8 u[16] = { 0x5e, 0x33, 0x4e, 0xc3, 0xc8, 0x38, 0x4a, 0xbf, 0x86, 0xe4, 0x2c, 0xd7, 0x50, 0x4c, 0x12, 0x2d }; CFUUIDBytes ub; memcpy(&ub, u, 16); node *a = n_arr(); add(a, n_uuid(u)); add(a, n_uuid(u)); CFUUIDRef c = CFUUIDCreateFromUUIDBytes(0, ub); cmp("array[uuid,uuid]", cfa(2, c, c), a); }
	roundtrip("[[null],strings,ints]", cfa(4, cfa(1, kCFNull), cfs("abc"), cfs("\xc3\xa9tude"), cfa(3, cfi(1), cfi(2), cfi(3))));
	roundtrip("{k:[x,y],n:5}", cfd(2, cfs("k"), cfa(2, cfs("x"), cfs("y")), cfs("n"), cfi(5)));
	roundtrip("[null,[v,7]]", cfa(2, kCFNull, cfa(2, cfs("v"), cfi(7))));
	return bad;
}
