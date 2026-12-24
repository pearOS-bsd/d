/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 * Client of the management calls of Apple's libTCC (the ones tccutil and System Settings use), for the differential test of tccd.  Build on a Mac and sign with mgmt.entitlements:
 *   clang mgmt.c -o mgmt -framework CoreFoundation -F/System/Library/PrivateFrameworks -framework TCC && codesign -f -s - -i com.pearos.tccmgmt --entitlements mgmt.entitlements mgmt
 * Usage: mgmt OP [ARG...]: info SERVICE | infoid BUNDLE-ID | set SERVICE BUNDLE-ID 0|1 | setpath SERVICE PATH 0|1 | reset SERVICE | resetid SERVICE BUNDLE-ID | resetpath SERVICE PATH */
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern CFArrayRef TCCAccessCopyInformation(CFStringRef service);
extern CFArrayRef TCCAccessCopyInformationForBundleId(CFStringRef bundle);
extern Boolean TCCAccessSetForBundleId(CFStringRef service, CFStringRef bundle, Boolean granted);
extern Boolean TCCAccessSetForPath(CFStringRef service, CFStringRef path, Boolean granted);
extern Boolean TCCAccessReset(CFStringRef service);
extern Boolean TCCAccessResetForBundleId(CFStringRef service, CFStringRef bundle);
extern Boolean TCCAccessResetForPath(CFStringRef service, CFStringRef path);
static CFStringRef s(const char *c) { return CFStringCreateWithCString(0, c, kCFStringEncodingUTF8); }
static void show(CFArrayRef a) {
	char b[4096];
	if (!a) { printf("NULL\n"); return; }
	printf("%ld record(s)\n", CFArrayGetCount(a));
	for (CFIndex i = 0; i < CFArrayGetCount(a); i++) {
		CFStringRef d = CFCopyDescription(CFArrayGetValueAtIndex(a, i));
		CFStringGetCString(d, b, sizeof b, kCFStringEncodingUTF8); printf("%s\n", b);
	}
}
int main(int argc, char **argv) {
	const char *op = argc > 1 ? argv[1] : "";
	if (!strcmp(op, "info") && argc > 2) show(TCCAccessCopyInformation(s(argv[2])));
	else if (!strcmp(op, "infoid") && argc > 2) show(TCCAccessCopyInformationForBundleId(s(argv[2])));
	else if (!strcmp(op, "set") && argc > 4) printf("set = %d\n", TCCAccessSetForBundleId(s(argv[2]), s(argv[3]), atoi(argv[4])));
	else if (!strcmp(op, "setpath") && argc > 4) printf("setpath = %d\n", TCCAccessSetForPath(s(argv[2]), s(argv[3]), atoi(argv[4])));
	else if (!strcmp(op, "reset") && argc > 2) printf("reset = %d\n", TCCAccessReset(s(argv[2])));
	else if (!strcmp(op, "resetid") && argc > 3) printf("resetid = %d\n", TCCAccessResetForBundleId(s(argv[2]), s(argv[3])));
	else if (!strcmp(op, "resetpath") && argc > 3) printf("resetpath = %d\n", TCCAccessResetForPath(s(argv[2]), s(argv[3])));
	else return 2;
	return 0;
}
