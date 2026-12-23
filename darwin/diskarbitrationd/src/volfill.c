/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * volfill: the volume keys of the descriptions of the mounted APFS volumes.
 *
 * On a Mac the description of a mounted volume has DAVolumeKind (apfs), DAVolumeName, DAVolumeUUID (the UUID of the volume, also DAMediaUUID), DAVolumeMountable = 1 and, for the data
 * volume, DAVolumeType (APFS), as measured on the Mac VM (tests webkit/calayerhost/dadump.c).  Apple's daemon sets them from the file system probe and from the unit state
 * _kDAUnitStateHasAPFS (the apfs.fs module of the Mac); neither exists here, so a disk of darwinator's registry came with a path and nothing else.  DesktopServices (the TNode volume list of
 * the Finder and of the open and save panel's view service) builds its volumes from these keys.
 * The values are read from the volume as a Mac program would: getattrlist(ATTR_VOL_NAME | ATTR_VOL_UUID) through the daemon's own _DAFileSystemCopyNameAndUUID, the media name when the
 * name is empty.  A timer of the main run loop fills a disk once its path is known and the keys are missing. */
#include <CoreFoundation/CoreFoundation.h>
#include <uuid/uuid.h>
#include <dispatch/dispatch.h>
#include "DADisk.h"
#include "DAFileSystem.h"
#include "DAMain.h"

static void fill(CFRunLoopTimerRef t, void *info)
{
	CFIndex i, n;

	if (gDADiskList == NULL)
		return;
	n = CFArrayGetCount(gDADiskList);
	for (i = 0; i < n; i++) {
		DADiskRef disk = (DADiskRef)CFArrayGetValueAtIndex(gDADiskList, i);
		CFURLRef path = (CFURLRef)DADiskGetDescription(disk, kDADiskDescriptionVolumePathKey);
		uuid_t u;
		CFStringRef name;
		CFUUIDRef uuid;
		CFArrayRef keys;
		CFTypeRef media;
		CFStringRef pathstr;

		if (path == NULL || DADiskGetDescription(disk, kDADiskDescriptionVolumeKindKey) != NULL)
			continue;
		memset(u, 0, sizeof(u));
		name = _DAFileSystemCopyNameAndUUID(NULL, path, &u);
		media = DADiskGetDescription(disk, kDADiskDescriptionMediaNameKey);
		if (name == NULL && media != NULL)
			name = CFStringCreateCopy(kCFAllocatorDefault, (CFStringRef)media);
		uuid = uuid_is_null(u) ? NULL : CFUUIDCreateWithBytes(kCFAllocatorDefault, u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7], u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]);
		DADiskSetDescription(disk, kDADiskDescriptionVolumeKindKey, CFSTR("apfs"));
		DADiskSetDescription(disk, kDADiskDescriptionVolumeMountableKey, kCFBooleanTrue);
		if (name != NULL) {
			DADiskSetDescription(disk, kDADiskDescriptionVolumeNameKey, name);
			CFRelease(name);
		}
		if (uuid != NULL) {
			DADiskSetDescription(disk, kDADiskDescriptionVolumeUUIDKey, uuid);
			if (DADiskGetDescription(disk, kDADiskDescriptionMediaUUIDKey) == NULL)
				DADiskSetDescription(disk, kDADiskDescriptionMediaUUIDKey, uuid);
			CFRelease(uuid);
		}
		pathstr = CFURLGetString(path);
		if (pathstr != NULL && !CFEqual(pathstr, CFSTR("file:///")))	/* the data volume has a type, the sealed system volume has not */
			DADiskSetDescription(disk, kDADiskDescriptionVolumeTypeKey, CFSTR("APFS"));
		(void)keys;
	}
}

__attribute__((constructor)) static void volfill_init(void)
{
	static dispatch_source_t timer;

	timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());	/* the daemon ends in dispatch_main(), not in a run loop */
	dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), NSEC_PER_SEC, NSEC_PER_SEC / 10);
	dispatch_source_set_event_handler(timer, ^{ fill(NULL, NULL); });
	dispatch_resume(timer);
}
