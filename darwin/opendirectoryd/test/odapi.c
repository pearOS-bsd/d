/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 * The OpenDirectory calls of pam_opendirectory through Apple's OpenDirectory.framework.  The same program runs against Apple's opendirectoryd and,
 * with odrename.dylib, against ours; the outputs must be identical (test/mac.sh).   odapi USER PASSWORD
 */
#include <CoreFoundation/CoreFoundation.h>
#include <OpenDirectory/OpenDirectory.h>
#include <stdio.h>

static long code(CFErrorRef e) { return e ? (long)CFErrorGetCode(e) : 0; }
static void
value(ODRecordRef r, CFStringRef attr, const char *label)
{
	CFArrayRef v = ODRecordCopyValues(r, attr, 0);
	char b[512] = "(none)";

	if (v && CFArrayGetCount(v)) CFStringGetCString(CFArrayGetValueAtIndex(v, 0), b, sizeof(b), kCFStringEncodingUTF8);
	printf("%s: %s\n", label, b);
}
int
main(int argc, char **argv)
{
	const char *user = argc > 1 ? argv[1] : "root", *pw = argc > 2 ? argv[2] : "x";
	const void *a[5] = { kODAttributeTypeAuthenticationAuthority, kODAttributeTypeHomeDirectory, kODAttributeTypeNFSHomeDirectory, kODAttributeTypeUserShell, kODAttributeTypeUniqueID };
	CFArrayRef attrs = CFArrayCreate(0, a, 5, &kCFTypeArrayCallBacks), v;
	CFStringRef u = CFStringCreateWithCString(0, user, kCFStringEncodingUTF8), right = CFStringCreateWithCString(0, pw, kCFStringEncodingUTF8);
	CFErrorRef e = 0;
	ODNodeRef n;
	ODRecordRef r;
	CFIndex i;
	int ok, shadow = 0;

	n = ODNodeCreateWithName(0, kODSessionDefault, CFSTR("/au-no-such-node"), &e);
	printf("unknown node: %d error %ld\n", n != 0, code(e));
	e = 0; n = ODNodeCreateWithNodeType(0, kODSessionDefault, kODNodeTypeAuthentication, &e);
	printf("authentication node: %d error %ld\n", n != 0, code(e));
	if (!n) return 1;
	e = 0; r = ODNodeCopyRecord(n, kODRecordTypeUsers, u, attrs, &e);
	printf("record: %d error %ld\n", r != 0, code(e));
	if (!r) return 0;
	value(r, kODAttributeTypeUniqueID, "uid");
	value(r, kODAttributeTypeNFSHomeDirectory, "home");
	value(r, kODAttributeTypeHomeDirectory, "home url");
	value(r, kODAttributeTypeUserShell, "shell");
	v = ODRecordCopyValues(r, kODAttributeTypeAuthenticationAuthority, 0);
	for (i = 0; v && i < CFArrayGetCount(v); i++)
		if (CFStringHasPrefix(CFArrayGetValueAtIndex(v, i), CFSTR(";ShadowHash;"))) shadow = 1;
	printf("shadow hash authority: %d\n", shadow);
	e = 0; ok = ODRecordAuthenticationAllowed(r, &e);
	printf("authentication allowed: %d error %ld\n", ok, code(e));
	e = 0; ok = ODRecordVerifyPassword(r, CFSTR("not-the-password"), &e);
	printf("wrong password: %d error %ld\n", ok, code(e));
	e = 0; ok = ODRecordVerifyPassword(r, right, &e);
	printf("the password: %d error %ld\n", ok, code(e));
	CFRelease(r); CFRelease(n);
	return 0;
}
