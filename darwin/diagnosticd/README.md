# diagnosticd

The server of live log streaming (`com.apple.diagnosticd`): Apple's `log stream` and Console talk to it.

## Protocol (as on macOS 26.7.2)

* A client sends `{action: 3, flags, types, stream_filter}` on an XPC connection (`stream_filter`: a binary property list, or none)
  and gets an empty reply (`{error: 1}` when not allowed: admin, `com.apple.private.logging.stream`, or a filter for its own pid).
* `libsystem_trace` of a program that logs sends `{action: 6, version: 2, entryData}` through an xpc pipe; diagnosticd forwards the
  same dictionary to the clients whose types, levels and filter match.  A client that does not keep up gets `{action: 12}` once.
* diagnosticd sets bit 8 of the comm page's atm configuration (`host_set_atm_diagnostic_flag`, darwinator) while there are clients,
  and publishes the merged filter in `/Library/Preferences/Logging/com.apple.diagnosticd.filter.plist`
  (`com.apple.system.logging.prefschanged`).

Build (FreeBSD): `sh build.sh OUT`.  Test on pearOS: `log stream --level debug --predicate 'process == "logemit"'` and run
`logemit` (`../logd/test`).

## Evidence

Apple's diagnosticd, libsystem_trace and LoggingSupport of 26.7.2 (reverse engineered), and the XPC traffic of `log stream` and of a
logging program recorded on the Mac.

## Not as on a Mac

* No kernel log stream (`/dev/oslog_stream`), no reflect listener (simulator), no exclave or bridgeOS streams.
* A client's right is checked with the `admin` group of `/etc/group`, not through Open Directory; no `darwinOS` variant entitlement.
* Its own log file is plain text (`/var/db/diagnostics/diagnosticd.0.log`), with fewer messages than Apple's.
* No transactions or pressured exit (the job has no `EnableTransactions`).
