# coreservicesd

pearOS replacement for the Mac's `/System/Library/CoreServices/coreservicesd` (job `com.apple.coreservicesd`, Mach service `com.apple.CoreServices.coreservicesd`, `ResetAtClose`).
This is the **CarbonCore** server (session per user, the shared FileIDTree "universe" with the volume ids, the shared cache, the seeds), **not** the Launch Services database daemon:
the Launch Services daemons are `lsd` (`com.apple.lsd.*`) and `launchservicesd` (`com.apple.coreservices.launchservicesd`), both in the LaunchServices repository.
The Mac's `coreservicesd` is a 27 KB `main` that calls `_CoreServicesServerMain` in CarbonCore; its wire (MIG) is in `research/docs/CORESERVICESD-WIRE.md`.

Plain C, raw Mach messages, no Apple header or code (same style as `../svc-stub`): `sh build.sh OUT` gives `OUT/coreservicesd` and `OUT/csd-probe` (FreeBSD VM: clang + ld64.lld; CI: `CC=clang LD64=ld64.lld`).

## What it does (13 of the 42 routines of the 4 subsystems; full table and layout: `research/docs/CORESERVICESD-WIRE.md`)
| id | routine | here |
|---|---|---|
| 10050 | ServerCheckin | session port per uid (MAKE_SEND descriptor), session options 0x10002, flag 1 |
| 10010 | GetSessionUID | uid of the session |
| 10019 | FindService | 0 for `FileIDTreeStorage` and `CSSeed`, -50 else |
| 10054 / 10052 / 10053 | the universe: connect (flags 3 and 7), map a segment, disconnect | the shared FileIDTree universe of CarbonCore: segments and entries, the per-client table, the session root entry, the FileIDTree root, one record per mount (`getfsstat`, the data volume of a paired boot volume folded into "/"); the system universe (uid 0) is made at the start, the universe of another uid is copied from it |
| 17020, 17022, 17024, 17025, 17026 | FileIDTree: FModWatch id (0), BootGUID, InitService, GetVRefNumForDevice, GetVRefNumForMountPath | done; the volume reference number is given on first use (-100 for "/") |
| other | | no reply (Apple does not answer an id it does not serve either; the caller gets the send-once notification) |

NOT done (this is why the image still uses the Mac's coreservicesd when the cache disk has it): InitVCBFields 17027 and the node entries behind 17027-17039 (names, hashes, `GetByRelativePath`), the Cacheable routines 10011-10018, ServerStatus 10051, the seeds 13004-13008,
mount / unmount notifications and the DiskArbitration feed (volumes are read once at the start and again when a device or mount path is not found), the IOKit and DiskArbitration fields of the volume record, the FSEvents id, the 32-bit and big-endian clients.
`wsbsd_coreservicesd_enable` in the image: AUTO (the Mac's when the disk has it, else ours), own, mac, NO (iso `etc-rc.conf`).

## Tools (lab VM, own directory)
- `csd-univ SERVICE [UID]`: connects the way CarbonCore does and prints the universe (header, root entries, volume records, strings) and the answers to 17024-17026, 17022, 17020.
- `csd-selftest [UID]`: our coreservicesd (a thread) and `csd-univ` in one process: no launchd, no service name; a launchd of your own is not possible on a lab VM that already has one (darwinator keeps one bootstrap port).
- `csd-capi`: Apple's own CarbonCore (`FSPathMakeRef`, `FSGetVolumeInfo`, `FSGetCatalogInfo`) against ours: `CSD_THREAD=1` runs our server in a thread under a service name registered for the pid (`bootstrap_register2`) that `CORESERVICESD_SERVICE_NAME` makes CarbonCore use; without it the call goes to the Mac's coreservicesd, to diff.
- `compare-universe.sh REFERENCE`: diff of `csd-selftest` against a dump of Apple's daemon (`research/docs/csd-universe/apple.txt`).
- `csd-probe`, `compare.sh`: the raw requests against two running daemons (below).

## Test: same client against Apple's and ours
`csd-probe SERVICE` sends the requests of CarbonCore's client and prints the replies.  Apple's daemon takes another service name from `CORESERVICESD_SERVICE_NAME` (found in CarbonCore),
so both run side by side under a private launchd (own directory, no system change):

    # jobs a.plist (Program = Apple's coreservicesd, CORESERVICESD_SERVICE_NAME=com.pearos.t.csdA) and o.plist (ours, argument com.pearos.t.csdO), MachServices of each name
    launchd a.plist o.plist &
    PROBE=out/csd-probe sh compare.sh com.pearos.t.csdA com.pearos.t.csdO

Result 2026-12-15 (lab VM, Apple's binary from macOS 26.7.2, x86_64): identical except `FindService FileIDTreeStorage` (Apple's answered -50 there, 0 in the earlier captures; the plug-in
did not load in this private launchd, cause not found: its log goes to the unified log) and the high bytes of flag words (Apple leaves them unset).
