# pboard (own)

The pasteboard server of pearOS: Mach service `com.apple.pasteboard.1`, the daemon behind CFPasteboard / NSPasteboard (copy and paste, drag and drop, Services).  Wire compatible with Apple's `/usr/libexec/pboard` of macOS 26.7.2, which today runs from the cache disk (`launchd/com.apple.pboard.plist`); this one is the replacement that needs no Apple file (`launchd/com.apple.pboard.own.plist`).  Plain C, raw XPC, no Apple header.

- `pbcore.c`: the protocol (header comment = the wire, from the decompiled client and server of CoreFoundation 5026.6.7.5).  `pboard.c`: the listener.
- Implemented (from the decompiled client; **not yet compared with Apple's daemon on a live system**): create, get-counts, begin-generation, register-entries, has-entries (owner flush on demand), refresh-cache, request-data, barrier, release, invalidate-cache / flush-entries to peers, owner death.
- Answered with an acknowledgement only: set-data-flags, make-generation-local, expiration, excluded-from-history, paste source, verification tokens, detect-*, restrict-extension, unique-promise-file, approval dialogs.  Not done: promise fulfilment (`fulfill-promise` to the owner), sandbox extensions, entitlement checks, the error codes of Apple's replies (taken as ENOENT / EAGAIN), the generation / change numbering at start.
- Test on any host: `sh test/run.sh` (a mock XPC; proves the server logic against the decompiled client's message order).  Live test and A/B against Apple's pboard: docs/development/DESKTOP-SERVICES.md "Pasteboard".
- Build: `sh build.sh OUTDIR` (FreeBSD llvm21, or `CC=clang LD64=ld64.lld` elsewhere).  `pboard [-v] [name=SERVICE]`.
