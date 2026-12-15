/* pstest: what a Mac program asks about power, through the real IOKit.framework (run it on pearOS, or on a Mac to compare).  BSD-2-Clause.
 *   pstest            sources, estimate, providing source, one assertion and the list of assertions
 *   pstest watch N    waits N seconds for IOPSNotificationCreateRunLoopSource and prints the sources at every change */
#include "../mac.h"

extern int printf(const char *, ...);
extern int fflush(void *);
extern unsigned sleep(unsigned);
extern CFTypeRef IOPSCopyPowerSourcesInfo(void);
extern CFTypeRef IOPSCopyPowerSourcesList(CFTypeRef);
extern CFTypeRef IOPSGetPowerSourceDescription(CFTypeRef, CFTypeRef);
extern CFStringRef IOPSGetProvidingPowerSourceType(CFTypeRef);
extern double IOPSGetTimeRemainingEstimate(void);
extern CFTypeRef IOPSNotificationCreateRunLoopSource(void (*)(void *), void *);
extern int IOPMAssertionCreateWithName(CFStringRef, u32, CFStringRef, u32 *);
extern int IOPMAssertionRelease(u32);
extern int IOPMCopyAssertionsByProcess(CFTypeRef *);
extern int IOPMCopyAssertionsStatus(CFTypeRef *);
extern CFTypeRef CFRunLoopGetCurrent(void);
extern void CFRunLoopAddSource(CFTypeRef, CFTypeRef, CFStringRef);
extern int CFRunLoopRunInMode(CFStringRef, double, u8);
extern const CFStringRef kCFRunLoopDefaultMode;
extern CFIndex CFArrayGetCount(CFTypeRef);
extern const void *CFArrayGetValueAtIndex(CFTypeRef, CFIndex);
extern CFStringRef CFCopyDescription(CFTypeRef);
extern u8 CFStringGetCString(CFStringRef, char *, CFIndex, u32);

static void
show(const char *what, CFTypeRef v)
{
	static char buf[8192];
	CFStringRef s;

	if (!v) {
		printf("%s: (null)\n", what);
		return;
	}
	s = CFCopyDescription(v);
	CFStringGetCString(s, buf, sizeof(buf), UTF8);
	printf("%s: %s\n", what, buf);
	CFRelease(s);
}

static void
sources(void *ctx)
{
	CFTypeRef info = IOPSCopyPowerSourcesInfo(), list = info ? IOPSCopyPowerSourcesList(info) : 0;

	(void)ctx;
	printf("sources: %ld\n", list ? CFArrayGetCount(list) : -1L);
	for (CFIndex i = 0; list && i < CFArrayGetCount(list); i++) {
		CFTypeRef d = IOPSGetPowerSourceDescription(info, CFArrayGetValueAtIndex(list, i));
		static const char *const keys[] = { "Name", "Type", "Power Source State", "Current Capacity", "Max Capacity", "Is Charging", "Time to Empty", "Time to Full Charge", "Current" };

		for (int k = 0; k < 9; k++) {
			CFStringRef key = CFStringCreateWithCString(0, keys[k], UTF8);

			show(keys[k], CFDictionaryGetValue(d, key));
			CFRelease(key);
		}
	}
	show("providing", IOPSGetProvidingPowerSourceType(0));
	printf("seconds remaining: %d\n", (int)IOPSGetTimeRemainingEstimate());
	fflush(0);
	if (list)
		CFRelease(list);
	if (info)
		CFRelease(info);
}

int
main(int argc, char **argv)
{
	CFStringRef type = CFStringCreateWithCString(0, "PreventUserIdleSystemSleep", UTF8), name = CFStringCreateWithCString(0, "pstest", UTF8);
	CFTypeRef by = 0, st = 0;
	u32 id = 0;
	int r;

	sources(0);
	if (argc > 2) {
		CFTypeRef src = IOPSNotificationCreateRunLoopSource(sources, 0);

		CFRunLoopAddSource(CFRunLoopGetCurrent(), src, kCFRunLoopDefaultMode);
		CFRunLoopRunInMode(kCFRunLoopDefaultMode, (double)strtoul(argv[2], 0, 10), 0);
		return (0);
	}
	r = IOPMAssertionCreateWithName(type, 255, name, &id);
	printf("assertion create: 0x%x, id %s\n", r, id ? "non zero" : "zero");
	fflush(0);
	r = IOPMCopyAssertionsByProcess(&by);
	printf("copy by process: 0x%x\n", r);
	show("by process", by);
	r = IOPMCopyAssertionsStatus(&st);
	show("status", st);
	printf("release: 0x%x\n", IOPMAssertionRelease(id));
	by = 0;
	IOPMCopyAssertionsByProcess(&by);
	show("after release", by);
	return (0);
}
