# fseventsd

pearOS replacement for the Mac's `fseventsd` (`/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/FSEvents.framework/Versions/A/Support/fseventsd`, job `com.apple.fseventsd`, Mach service `com.apple.FSEvents`).
Apple's real `FSEvents.framework` client (CoreServices) talks to it unchanged.  Plain C, raw Mach messages, no Apple code (same style as `../coreservicesd`).  Evidence, wire and findings: `docs/development/FSEVENTSD.md` (docs repository).

## What it does
1. **Kernel stream**: opens `/dev/fsevents`, `FSEVENTS_CLONE` (0x80187301), reads the records of xnu `bsd/vfs/vfs_fsevents.c copy_out_kfse`: `int32 type, int32 pid, args (u16 type, u16 len, data)..., u16 0xb33f`
   (STRING path with NUL, DEV, INO, MODE, UID, GID(=document id), INT64 time; a rename has a second STRING; COMPACT FINFO is parsed too).  Verified against the real kernel stream of the Mac VM (`test/fsdump.c`).
2. **Events**: numbers them (ids continue from the newest log file), merges events of one path closer than 3 s into one entry with the flags ORed and the newest id, translates kernel types and the file mode to the flag bits the framework decodes.
3. **History** per volume in `<volume>/.fseventsd` as Apple's: `fseventsd-uuid` (36 characters), gzip files (compressed with the Mac's libz) named by the next event id (16 hex digits) holding `3SLD` pages (CRC-32 0x04C11DB7 in the header, records `path\0 id u64 flags u32 inode u64 docid u32`).  Marker files `ignore` / `no_log` are honoured.
4. **Service** `com.apple.FSEvents`, MIG subsystem 66000-66006 (register, flush, get server uuid, get current event id, last event id before time, purge, unregister), callback 67000 to the client's port: replay since an id, `HistoryDone`, `FlushSync`, `FSEventsCopyUUIDForDevice`, `FSEventsPurgeEventsForDeviceUpToEventId` (root only), latency, NoDefer, IgnoreSelf / MarkSelf, exclusion paths, directory-level streams (no FileEvents), device-relative streams.

5. **Volumes**: a volume that appears or goes is reported with `kFSEventStreamEventFlagMount` / `Unmount` on its path, as on macOS 26.7.2 (EVFILT_FS and the mount table); dropped kernel events reach every stream as `MustScanSubDirs | KernelDropped`. Lab VM: a `mount` / `umount` of a memory disk under `/Volumes` gives flags `0x40` / `0x80` to Apple's client (the dropped case is not provoked in a test).

Not done: the ACL of `.fseventsd`, rotation of old log files (`com.apple.fseventsd.daily`), `UnmountPending`, `sl-compat` and `resetlogs`, client entitlement checks, Apple's exact merge window and replay order, `SDK/src/FSEvents.m` (polling) still to be removed.

## Build and run
    sh build.sh OUT        # FreeBSD VM: clang + ld64.lld; CI: CC=clang LD64=ld64.lld   -> OUT/fseventsd, OUT/fsfeed
    fseventsd              # job launchd/com.apple.fseventsd.plist; FSEVENTSD_LOG=1 logs, FSEVENTSD_FEED=file|fifo replaces /dev/fsevents (tests)

`fsfeed` is a **test stand-in for the kernel** (it does a real file operation and writes the record the kernel would have written); it is not part of the image.  Until darwinator's `/dev/fsevents` emits real events
the daemon reads nothing in production; with the stub it serves history only.  `SDK/src/FSEvents.m` (polling) stays until the real path runs end to end on the image.

## Test
`test/fsprobe.c` is a client of Apple's real framework (build it on a Mac); `test/scenarios.sh` runs five scenarios (live events, replay since an id, directory level, uuid / current id, purge / before-time).  The same file runs against Apple's daemon on a Mac and against ours on the lab VM
(`test/vm-run.sh`); `test/expected-apple.txt` / `expected-pearos-real-kernel.txt` are the two outputs of 2026-12-20 (identical; run with the real `/dev/fsevents` of darwinator `feat/fsevents-kernel`, no stand-in; Apple's own output varies by one split event from run to run).  `test/ops.sh` (hard links, rename after a gap, directories) is compared the same way: `expected-ops-*.txt`, the differences left are the kernel's (see the doc).
