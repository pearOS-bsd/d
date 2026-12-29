# pboard (own)

The pasteboard server of pearOS: Mach service `com.apple.pasteboard.1`, the daemon behind CFPasteboard / NSPasteboard (copy and paste, drag and drop, Services).  Wire compatible with Apple's `/usr/libexec/pboard` of macOS 26.7.2, which today runs from the cache disk (`launchd/com.apple.pboard.plist`); this one is the replacement that needs no Apple file (`launchd/com.apple.pboard.own.plist`).  Plain C, raw XPC, no Apple header.

- `pbcore.c`: includes CoreFoundation/src/CFPearPasteboardCore.c (sibling checkout), the protocol (header comment = the wire, from the decompiled client and server of CoreFoundation 5026.6.7.5).  `pboard.c`: the listener.
- Compared with Apple's pboard on a live macOS 26.7.2 (2026-12-24) with CoreFoundation's `tests/parity/pasteboard.c` (all the calls Foundation,
  AppKit and HIServices make: copy and paste, several items, error codes, promises and their resolving, file promise records, batching,
  another process taking over): the same lines with Apple's CoreFoundation as client of either daemon.
- Each CFPasteboardRef has its own uuid (create), one connection may hold several; a promise is fulfilled with a message that waits for the
  owner's reply; a reader of entries that were only announced (has-entries) makes the server ask the owner to flush first.
- Answered with an acknowledgement or an error only: make-generation-local, expiration, excluded-from-history (set), verification tokens,
  detect-*, restrict-extension, unique-promise-file, approval dialogs.  Not done: sandbox extensions, entitlement checks, file promise names.
- Test on any host: `sh test/run.sh` (a mock XPC; proves the server logic against the decompiled client's message order).  Live test and A/B against Apple's pboard: docs/development/DESKTOP-SERVICES.md "Pasteboard".
- Build: `sh build.sh OUTDIR` (FreeBSD llvm21, or `CC=clang LD64=ld64.lld` elsewhere).  `pboard [-v] [name=SERVICE]`.
