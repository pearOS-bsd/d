# diskarbitrationd

Apple's `diskarbitrationd` (source: `IOKit/upstream/DiskArbitration`, APSL 2.0, unmodified) built for Mach-O on FreeBSD, to replace the stand-in that only takes the service `com.apple.DiskArbitration.diskarbitrationd`.

    sh build.sh OUTDIR [WORK]      # WORK: the work directory of dyld/tools/sdk/build-dyld.sh

State (2026-12-01): compiles and links; **not run yet**.

* `compat/` — our own declarations for the interfaces that are closed or not in the header tree (FSKit's header, MediaKit, CoreStorage, parts of XPC, Security, libsystem private headers).
* `src/absent.c` — nothing for the parts that need closed frameworks (`DAUserFSMount.m`: FSKit/UserFS; `DATelemetry.m`: CoreAnalytics).
* The build switches `DA_FSKIT` off in its copy of `DiskArbitrationPrivate.h`.
