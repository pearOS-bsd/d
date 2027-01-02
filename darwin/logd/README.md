# logd

The daemon of Apple's unified logging (`com.apple.logd`). Programs send `os_log` tracepoints as firehose chunks (libdispatch's protocol, MIG
subsystem `firehose` 11600); logd writes them in Apple's formats, so Apple's `log show` reads them:

* `/var/db/diagnostics/{Persist,Special,Signpost}/*.tracev3`, `/var/db/diagnostics/timesync/*.timesync`
* `/var/db/uuidtext/XX/...` (format strings of a program) and `/var/db/uuidtext/dsc/UUID` (those of the shared cache)

The firehose server is Apple's `libfirehose_server` (libdispatch, Apache-2.0), compiled from a checkout of `pearOS-bsd/libdispatch`.
Build (FreeBSD): `sh build.sh OUT HDRS LIBDISPATCH`. Test: `test/` (`logemit` writes messages; read the files with `log show --archive`).

## Evidence

macOS 26.7.2: the files of a `log collect` archive, `libsystem_trace` (`_os_log_create`: subsystem records in the metadata buffer of the
firehose buffer header), Apple's `log show` reading what this logd wrote. The chunk layouts of tracev3 are not published; field names
follow the parser `mandiant/macos-UnifiedLogs` (Apache-2.0, read only).

## Not as on a Mac

* No `diagnosticd`: `log stream` does not work.
* Only chunks that programs have pushed are on disk: no snapshot of the live buffers (`log collect`, `log show` of the last seconds).
* Memory-only messages (info, debug) are dropped: no in-memory buffer, no persist-on-error.
* No logging preferences are published (`firehose_server_get_logging_prefs`): the profiles under `Logging/` are not applied by logd.
* No kernel log (`/dev/oslog`), no oversize, statedump or simpledump chunks written by logd itself, no `logd_helper`.
* Rotation: 10 MB a file, 20 files a folder, not Apple's quotas and TTL purge.
* No `com.apple.logd.admin`, `.events`, `.realtime`, `.watchdog`, `.cachedelete` services, no `/var/run/syslog` socket.
