# coreservicesd

pearOS replacement for the Mac's `/System/Library/CoreServices/coreservicesd` (job `com.apple.coreservicesd`, Mach service `com.apple.CoreServices.coreservicesd`, `ResetAtClose`).
This is the **CarbonCore** server (session per user, the shared FileIDTree "universe" with the volume ids, the shared cache, the seeds), **not** the Launch Services database daemon:
the Launch Services daemons are `lsd` (`com.apple.lsd.*`) and `launchservicesd` (`com.apple.coreservices.launchservicesd`), both in the LaunchServices repository.
The Mac's `coreservicesd` is a 27 KB `main` that calls `_CoreServicesServerMain` in CarbonCore; its wire (MIG) is in `research/docs/CORESERVICESD-WIRE.md`.

Plain C, raw Mach messages, no Apple header or code (same style as `../svc-stub`): `sh build.sh OUT` gives `OUT/coreservicesd` and `OUT/csd-probe` (FreeBSD VM: clang + ld64.lld; CI: `CC=clang LD64=ld64.lld`).

## What it does (layout and the table of the routines: `research/docs/CORESERVICESD-WIRE.md`)
Every routine of the four subsystems: ServerStatus (root only; a subset of Apple's text and plist, no per-session dumps), the enumeration cache and the transactions of file operations (17036-17039), check-in, session uid, FindService, the shared universe with one
record per mount and the node entries (non-ASCII names hashed as CarbonCore does), FileIDTree 17019-17035, CSSeed, the Cacheable routines with the three factories: `FSReservation` (file name
reservations), `CLVCacheable` (the CarbonLazyValues table) and `ComponentMgr` (the components of `/System/Library/Components` and `/Library/Components`, and those of each user's
`~/Library/Components`, which the client scans and pushes; without it a client
registers no system component). Directories of more than 16 entries are split into a tree by the hash, as Apple's.  Volumes follow mounts and unmounts.  The Dock and Finder of macOS behave the same on it as on the Mac's daemon, so the image runs it by default
(`wsbsd_coreservicesd_enable` in iso `etc-rc.conf`: AUTO = ours, own, mac, NO).

## Tools (lab VM, own directory)
- `csd-univ SERVICE [UID]`: connects the way CarbonCore does and prints the universe (header, root entries, volume records, strings) and the answers to 17024-17026, 17022, 17020.
- `csd-selftest [UID]`: our coreservicesd (a thread) and `csd-univ` in one process: no launchd, no service name; a launchd of your own is not possible on a lab VM that already has one (darwinator keeps one bootstrap port).
- `csd-capi`: Apple's own CarbonCore (`FSPathMakeRef`, `FSGetVolumeInfo`, `FSGetCatalogInfo`) against ours: `CSD_THREAD=1` runs our server in a thread under a service name registered for the pid (`bootstrap_register2`) that `CORESERVICESD_SERVICE_NAME` makes CarbonCore use; without it the call goes to the Mac's coreservicesd, to diff.
- `compare-universe.sh REFERENCE`: diff of `csd-selftest` against a dump of Apple's daemon (`research/docs/csd-universe/apple.txt`).
- `csd-resv`: `FSReservationCreateWithPath` / `Acquire` / `Relinquish` through Apple's CarbonCore; `test/resv-mac.sh` (CI, on a Mac) diffs ours against
  the Mac's daemon.
- `csd-comp`: Apple's Component Manager (`FindNextComponent`, `OpenDefaultComponent`); `test/comp-mac.sh` (CI, on a Mac) diffs ours against the Mac's daemon.
- `csd-cache [SERVICE [FILE [comp]]]`: the cacheable requests of CarbonCore's client and ServerStatus, raw; no SERVICE (or "") = our server in a thread; FILE receives the tables.  Apple's 26.7.2 daemon exits on a cacheable handle it does not know.
- `csd-probe`, `compare.sh`: the raw requests against two running daemons (below).

## Test: same client against Apple's and ours
`csd-probe SERVICE` sends the requests of CarbonCore's client and prints the replies.  Apple's daemon takes another service name from `CORESERVICESD_SERVICE_NAME` (found in CarbonCore),
so both run side by side under a private launchd (own directory, no system change):

    # jobs a.plist (Program = Apple's coreservicesd, CORESERVICESD_SERVICE_NAME=com.pearos.t.csdA) and o.plist (ours, argument com.pearos.t.csdO), MachServices of each name
    launchd a.plist o.plist &
    PROBE=out/csd-probe sh compare.sh com.pearos.t.csdA com.pearos.t.csdO

Result 2026-12-15 (lab VM, Apple's binary from macOS 26.7.2, x86_64): identical except `FindService FileIDTreeStorage` (Apple's answered -50 there, 0 in the earlier captures; the plug-in
did not load in this private launchd, cause not found: its log goes to the unified log) and the high bytes of flag words (Apple leaves them unset).
