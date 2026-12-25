# sysmond

`com.apple.sysmond` (`/usr/libexec/sysmond` on the Mac): the process list that `libsysmon.dylib` asks for; `pgrep` and `pkill` use it.
Ours is `/usr/libexec/pearos/sysmond` with `launchd/com.apple.sysmond.plist`. The client library is in libsystem (`src/closed/sysmon`).

The protocol (libsysmon of macOS 26.7.2, disassembled, and the answers of Apple's sysmond observed):

| what | contents |
|---|---|
| request (message) | `Type` uint64 (1 process, 2, 3), `Attributes` data, a bitmap (10, 5, 2 bytes by type; attribute `a` is bit `a%8` of byte `a/8`), `Flags` uint64 |
| answer (a message, not an XPC reply) | `Header` data (the bitmap), `Table` array of rows, `Timestamp` date; a row is an array with one value per set bit, ascending |
| attributes served | 1 flags, 4 pid, 5 ppid, 6 uid, 8 ruid, 9 rgid, 12 comm, 15 pgid, 17 tdev (-1: none), 20 start (date), 44 arguments |
| who may ask | the entitlement `com.apple.sysmond.client`; others are disconnected |

Not served: the other attributes, types 2 and 3, and Apple's `force_deserialization_on_clientside` right.

Build: `sh build.sh OUT` (FreeBSD or Linux with `ld64.lld`). Test: `sh test/mac.sh WORKDIR` on a Mac (the same request to Apple's daemon and to ours, rows compared).
