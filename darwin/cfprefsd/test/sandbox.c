/* SPDX-License-Identifier: BSD-2-Clause */
/* cfprefsd with an App Sandbox client: where each domain lands, what is refused (sandbox.sh replaces @ID@). */
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

extern int sandbox_check(pid_t, const char *, int, ...);

#define GROUP "PEAR0TEST0.@ID@"

static void
checks(const char *dom)
{
	/* 6 = SANDBOX_FILTER_PREFERENCE_DOMAIN, 0x40000000 = SANDBOX_CHECK_NO_REPORT */
	printf("check %-28s read=%d write=%d\n", dom, sandbox_check(getpid(), "user-preference-read", 6 | 0x40000000, dom),
	    sandbox_check(getpid(), "user-preference-write", 6 | 0x40000000, dom));
}

static void
show(const char *tag, CFStringRef app, CFStringRef key)
{
	CFPropertyListRef v = CFPreferencesCopyAppValue(key, app);
	char b[256] = "(nil)";
	if (v) {
		CFStringRef d = CFCopyDescription(v);
		CFStringGetCString(d, b, sizeof b, kCFStringEncodingUTF8);
		CFRelease(d);
		CFRelease(v);
	}
	for (char *p = b; *p; p++) if (*p == '\n') *p = ' ';
	printf("%s = %s\n", tag, b);
}

int
main(int argc, char **argv)
{
	const char *doms[] = { "com.pear.test.@ID@", "com.apple.dock", "com.pear.test.other.@ID@", "kCFPreferencesAnyApplication", GROUP, "com.apple.universalaccess" };
	for (int i = 0; i < 6; i++) checks(doms[i]);

	show("read own before", CFSTR("com.pear.test.@ID@"), CFSTR("k"));
	show("read other before", CFSTR("com.pear.test.other.@ID@"), CFSTR("seed"));
	show("read group seed", CFSTR(GROUP), CFSTR("seed"));

	CFStringRef own = CFSTR("com.pear.test.@ID@");
	CFPreferencesSetAppValue(CFSTR("k"), CFSTR("own"), own);
	printf("sync own %d\n", CFPreferencesAppSynchronize(own));
	CFPreferencesSetAppValue(CFSTR("k"), CFSTR("group"), CFSTR(GROUP));
	printf("sync group %d\n", CFPreferencesAppSynchronize(CFSTR(GROUP)));
	CFPreferencesSetAppValue(CFSTR("k"), CFSTR("other"), CFSTR("com.pear.test.other.@ID@"));
	printf("sync other %d\n", CFPreferencesAppSynchronize(CFSTR("com.pear.test.other.@ID@")));
	CFPreferencesSetValue(CFSTR("pearTest@ID@"), CFSTR("x"), kCFPreferencesAnyApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
	printf("sync global %d\n", CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost));
	show("read global back", own, CFSTR("pearTest@ID@"));
	CFPreferencesSetValue(CFSTR("k"), CFSTR("byhost"), own, kCFPreferencesCurrentUser, kCFPreferencesCurrentHost);
	printf("sync byhost %d\n", CFPreferencesSynchronize(own, kCFPreferencesCurrentUser, kCFPreferencesCurrentHost));
	show("read other after", CFSTR("com.pear.test.other.@ID@"), CFSTR("k"));
	return 0;
}
