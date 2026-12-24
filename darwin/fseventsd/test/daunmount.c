/* daunmount VOLUMEPATH: unmounts through DiskArbitration (DADiskUnmount), so that fseventsd's unmount approval is asked, as for a Finder eject.  Build: cc -o daunmount daunmount.c -framework DiskArbitration -framework CoreFoundation */
#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>
#include <stdio.h>
#include <string.h>
static int rc = 2;
static void done(DADiskRef disk, DADissenterRef d, void *c) { if (d) printf("unmount refused 0x%x\n", (unsigned)DADissenterGetStatus(d)); else printf("unmount ok\n"); rc = d != NULL; CFRunLoopStop(CFRunLoopGetCurrent()); }
int main(int argc, char **argv)
{
	if (argc < 2) return 2;
	DASessionRef s = DASessionCreate(NULL);
	CFURLRef u = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)argv[1], strlen(argv[1]), true);
	DADiskRef k = s ? DADiskCreateFromVolumePath(NULL, s, u) : NULL;
	if (!k) { printf("no disk for %s\n", argv[1]); return 2; }
	DASessionScheduleWithRunLoop(s, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
	DADiskUnmount(k, kDADiskUnmountOptionDefault, done, NULL);
	CFRunLoopRunInMode(kCFRunLoopDefaultMode, 30, false);
	return rc;
}
