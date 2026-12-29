# fseventsd

pearOS replacement for the Mac's `fseventsd` (`/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/FSEvents.framework/Versions/A/Support/fseventsd`, job `com.apple.fseventsd`, Mach service `com.apple.FSEvents`).
Apple's real `FSEvents.framework` client (CoreServices) talks to it unchanged.  Plain C, raw Mach messages, no Apple code (same style as `../coreservicesd`).  Evidence, wire and findings: `docs/development/FSEVENTSD.md` (docs repository).

## What it does
1. **Kernel stream**: opens `/dev/fsevents`, `FSEVENTS_CLONE` (0x80187301), reads the records of xnu `bsd/vfs/vfs_fsevents.c copy_out_kfse`: `int32 type, int32 pid, args (u16 type, u16 len, data)..., u16 0xb33f`
   (STRING path with NUL, DEV, INO, MODE, UID, GID(=document id), INT64 time; a rename has a second STRING; COMPACT FINFO is parsed too).  Verified against the real kernel stream of the Mac VM (`test/fsdump.c`).
2. **Events**: numbers them (ids continue from the newest log file), translates kernel types and the file mode to the flag bits the framework decodes, and merges as Apple's: one entry per path, inode and "ignores itself" sender class while a consumer still holds it (a client that has not been sent it, or the disk logger, latency 30 s or half a full queue). Paths under `.Spotlight-V100`, `.fseventsd`, `.MobileBackups`, `Backups.backupdb` and `.ubd` are never logged.
3. **History** per volume in `<volume>/.fseventsd` as Apple's: `fseventsd-uuid` (36 characters), gzip files (compressed with the Mac's libz) named by the next event id (16 hex digits) holding `3SLD` pages (CRC-32 0x04C11DB7 in the header, records `path\0 id u64 flags u32 inode u64 docid u32`).  Marker files `ignore` / `no_log` are honoured.
   A watched path is kept with its symbolic links resolved: a stream on a link to a directory reports the directory's files under their real names, as on macOS 26.7.2.

4. **Service** `com.apple.FSEvents`, MIG subsystem 66000-66006 (register, flush, get server uuid, get current event id, last event id before time, purge, unregister), callback 67000 to the client's port: replay since an id, `HistoryDone`, `FlushSync`, `FSEventsCopyUUIDForDevice`, `FSEventsPurgeEventsForDeviceUpToEventId` (root only), replay one event per path sorted by path, latency, NoDefer, IgnoreSelf / MarkSelf, exclusion paths, directory-level streams (no FileEvents), device-relative streams, the file and document id of extended data and CF_DOCID (after the path's NUL in the blob). The latency of the register message is an integer number of microseconds.

5. **Volumes**: a volume that appears or goes is reported with `kFSEventStreamEventFlagMount` / `Unmount` on its path, as on macOS 26.7.2 (EVFILT_FS and the mount table); dropped kernel events reach every stream as `MustScanSubDirs | KernelDropped`. Lab VM: a `mount` / `umount` of a memory disk under `/Volumes` gives flags `0x40` / `0x80` to Apple's client (the dropped case is not provoked in a test).

6. **Access**: a client with `com.apple.private.vfs.authorized-access`, or root, gets everything; any other client only what its uid and groups can stat (ENOENT: the parent is readable, or the watched root is the client's), as Apple's. Mount and Unmount bypass the check.
7. **Directory `.fseventsd`**: mode 0700 and Apple's ACL (`everyone allow readextattr`). Logs close at 4 MB; there is no age rotation. Once a day, only on a volume very low on space (`HFSIOC_GET_VERY_LOW_DISK`) and at most every 7 days: the logs are deleted, the UUID changes, `fseventsd-config` records the old UUID and last id. An unreadable UUID removes the old logs.
8. **Unmount**: DiskArbitration unmount approval writes the volume's log and approves (Apple's `UnmountPending`; clients see no event). `SIGTERM` writes the log too.
9. **History against the volume** (at the first use of a volume): `HFSIOC_GET_MOUNT_TIME` / `HFSIOC_GET_LAST_MTIME` against the ctime of `fseventsd-uuid`, which is touched when the daemon lets go of a volume. A volume written while nobody logged, or a daemon that was away, gets empty logs and a new UUID. A volume that answers neither request keeps no history across mounts.
10. **Slow clients**: at most 32 events a message; a client holds at most 456 waiting events (8191 with `FullHistory`); what does not fit, or what a client does not take for 10 s, is dropped and the client gets one `UserDropped` event.
11. **Replay** reads no further in a page than a `.fseventsd/sl-compat` record. **Sandbox**: clients that are filtered are also asked with `sandbox_check_by_audit_token(file-read-metadata)`.

12. **Log files**: `1SLD`, `2SLD` and `3SLD` pages of either byte order are read (`3SLD` is written); files out of order (names 2^31 ids apart, an older ctime after a newer one) are removed with a new UUID. A root that cannot be written (read-only) keeps its log in `/private/var/db/fseventsd`.

Outside the daemon: native FreeBSD programs make no events.

## Build and run
    sh build.sh OUT        # FreeBSD VM: clang + ld64.lld; CI: CC=clang LD64=ld64.lld   -> OUT/fseventsd, OUT/fsfeed
    fseventsd              # job launchd/com.apple.fseventsd.plist; FSEVENTSD_LOG=1 logs, FSEVENTSD_FEED=file|fifo replaces /dev/fsevents (tests)

`fsfeed` is a **test stand-in for the kernel** (it does a real file operation and writes the record the kernel would have written); it is not part of the image.

## Test
`test/fsprobe.c` is a client of Apple's real framework (build it on a Mac); `test/scenarios.sh` runs five scenarios (live events, replay since an id, directory level, uuid / current id, purge / before-time).  The same file runs against Apple's daemon on a Mac and against ours on the lab VM
(`test/vm-run.sh`); `test/expected-apple.txt` / `expected-pearos-real-kernel.txt` are the two outputs of 2026-12-20 (identical; run with the real `/dev/fsevents` of darwinator `feat/fsevents-kernel`, no stand-in; Apple's own output varies by one split event from run to run).  `test/ops.sh` (hard links, rename after a gap, directories) is compared the same way: `expected-ops-*.txt`, the differences left are the kernel's (see the doc).
`test/unit.c` checks sl-compat, the client queue and the history check without taking the service (Mac and pearOS).  `test/access.sh` compares what a non-root client sees (same set on both systems); `test/daunmount.c` asks DiskArbitration to unmount a volume, `test/datest.c` runs only the daemon's approval thread (used on the Mac against Apple's diskarbitrationd).
