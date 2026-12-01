# diskarbitrationd

Apple's `diskarbitrationd` (source: `IOKit/upstream/DiskArbitration`, APSL 2.0, unmodified) built for Mach-O on FreeBSD, to replace the stand-in that only takes the service `com.apple.DiskArbitration.diskarbitrationd`.

    sh build.sh OUTDIR [WORK]      # WORK: the work directory of dyld/tools/sdk/build-dyld.sh

State (2026-12-01): runs on the pearOS ISO as the launchd job `launchd/com.apple.diskarbitrationd.plist`; a client of the Mac's `DiskArbitration.framework` (`dacheck`) creates a session with it.  **No disk appears yet.**  Not in the image.

Needs `configd` to accept `notifyviaport` (20021) and `notifyset` (20025): `d/darwin/svc-stub` answers both.

* `compat/` — our own declarations for the interfaces that are closed or not in the header tree (FSKit's header, MediaKit, CoreStorage, parts of XPC, Security, libsystem private headers).
* `src/absent.c` — nothing for the parts that need closed frameworks (`DAUserFSMount.m`: FSKit/UserFS; `DATelemetry.m`: CoreAnalytics).
* The build switches `DA_FSKIT` off in its copy of `DiskArbitrationPrivate.h`.
