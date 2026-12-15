# coreservicesd

pearOS replacement for the Mac's `/System/Library/CoreServices/coreservicesd` (job `com.apple.coreservicesd`, Mach service `com.apple.CoreServices.coreservicesd`, `ResetAtClose`).
This is the **CarbonCore** server (session per user, the shared FileIDTree "universe" with the volume ids, the shared cache, the seeds), **not** the Launch Services database daemon:
the Launch Services daemons are `lsd` (`com.apple.lsd.*`) and `launchservicesd` (`com.apple.coreservices.launchservicesd`), both in the LaunchServices repository.
The Mac's `coreservicesd` is a 27 KB `main` that calls `_CoreServicesServerMain` in CarbonCore; its wire (MIG) is in `research/docs/CORESERVICESD-WIRE.md`.

Plain C, raw Mach messages, no Apple header or code (same style as `../svc-stub`): `sh build.sh OUT` gives `OUT/coreservicesd` and `OUT/csd-probe` (FreeBSD VM: clang + ld64.lld; CI: `CC=clang LD64=ld64.lld`).

## What it does (fraction: 5 of the 4 subsystems' 42 routines; see the wire doc)
| id | routine | here |
|---|---|---|
| 10050 | ServerCheckin | session port per uid (MAKE_SEND descriptor), session options 0x10002, flag 1 |
| 10010 | GetSessionUID | uid of the session |
| 10019 | FindService | 0 for `FileIDTreeStorage` and `CSSeed`, -50 else |
| 10053 | UniverseDisconnect | flag 0 (no universe connection) |
| 10052 / 10054 | UniverseMapSharedSegment / InitializeConnection | Apple's failure answer (flag 0, address 0) |
| other | | no reply (Apple does not answer an id it does not serve either; the caller gets the send-once notification) |

NOT done: the universe itself (10054 must return the client address of a shared region and 10052 map it: `FileIDTreeStorage` volume records), the FileIDTree routines 17020-17039
(`GetVRefNumForDevice` is the one `lsd` waits in when Apple's daemon runs on pearOS), status 10051, the Cacheable routines 10011-10018, the seeds 13004-13008, the FSEvents/DiskArbitration feeds.
Until then the svc-stub stand-in or Apple's own binary (`wsbsd_coreservicesd_enable`) stays in the image.

## Test: same client against Apple's and ours
`csd-probe SERVICE` sends the requests of CarbonCore's client and prints the replies.  Apple's daemon takes another service name from `CORESERVICESD_SERVICE_NAME` (found in CarbonCore),
so both run side by side under a private launchd (own directory, no system change):

    # jobs a.plist (Program = Apple's coreservicesd, CORESERVICESD_SERVICE_NAME=com.pearos.t.csdA) and o.plist (ours, argument com.pearos.t.csdO), MachServices of each name
    launchd a.plist o.plist &
    PROBE=out/csd-probe sh compare.sh com.pearos.t.csdA com.pearos.t.csdO

Result 2026-12-15 (lab VM, Apple's binary from macOS 26.7.2, x86_64): identical except `FindService FileIDTreeStorage` (Apple's answered -50 there, 0 in the earlier captures; the plug-in
did not load in this private launchd, cause not found: its log goes to the unified log) and the high bytes of flag words (Apple leaves them unset).
