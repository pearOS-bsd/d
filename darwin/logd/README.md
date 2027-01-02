# logd

The daemon of Apple's unified logging (`com.apple.logd`). Programs send `os_log` tracepoints as firehose chunks (libdispatch's protocol, MIG
subsystem `firehose` 11600); logd writes them in Apple's formats, so Apple's `log show` reads them:

* `/var/db/diagnostics/{Persist,Special,Signpost}/*.tracev3`, `/var/db/diagnostics/timesync/*.timesync`
* `/var/db/uuidtext/XX/...` (format strings of a program) and `/var/db/uuidtext/dsc/UUID` (those of the shared cache)

It also serves `com.apple.logd.admin` (XPC), which `log` uses for the local store: operation 6 hands it the three folders, 11 writes the
buffers out, 1 writes a snapshot of the buffers not yet on disk (so `log show` sees running programs and their info messages).
`log` needs `/var/db/diagnostics/version.plist` and the sysctl `kern.bootsessionuuid` (darwinator).

The firehose server is Apple's `libfirehose_server` (libdispatch, Apache-2.0), compiled from a checkout of `pearOS-bsd/libdispatch`.
Build (FreeBSD): `sh build.sh OUT HDRS LIBDISPATCH`. Test: `test/` (`logemit` writes messages; read the files with `log show --archive`).

## Evidence

macOS 26.7.2: the files of a `log collect` archive, `libsystem_trace` (`_os_log_create`: subsystem records in the metadata buffer of the
firehose buffer header), Apple's `log show` reading what this logd wrote. The chunk layouts of tracev3 are not published; field names
follow the parser `mandiant/macos-UnifiedLogs` (Apache-2.0, read only).

## Not as on a Mac

* `log stream` is not logd's: `../diagnosticd`.
* Memory-only messages (info, debug) are only in a live snapshot, while their program runs: no in-memory buffer kept by logd, no
  persist-on-error.
* `log collect` and `log config` are not served.
* No logging preferences are published (`firehose_server_get_logging_prefs`): the profiles under `Logging/` are not applied by logd.
* No kernel log (`/dev/oslog`), no oversize, statedump or simpledump chunks written by logd itself, no `logd_helper`.
* Rotation: 10 MB a file, 20 files a folder, not Apple's quotas and TTL purge.
* No `com.apple.logd.events`, `.realtime`, `.watchdog`, `.cachedelete` services (and only operations 1, 6, 10, 11 of `.admin`), no `/var/run/syslog` socket.
