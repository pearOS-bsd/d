# filecoordinationd

The file coordination daemon of pearOS, the host that Apple's `/usr/sbin/filecoordinationd` (macOS 26.7.2, Foundation-5026.6.7.5) is.  Evidence: docs `development/APPS-ON-PEAROS.md` (section "File coordination", 2026-12-19).

- **`com.apple.FileCoordination` (NSFileCoordinator, NSFilePresenter, NSDocument)**: Apple's daemon is 160 KB of glue: its entry point (decompiled with Ghidra) makes an `NSXPCListener` for `com.apple.FileCoordination` on the main queue, gives it to Foundation's own `NSFileAccessArbiter` (`initWithQueue:isSubarbiter:listener:`), which is the listener's delegate and does all the work (claims, conflicts, presenters, the protocol `NSFileAccessArbiterXPCInterface`).  Ours does exactly that with the Foundation that runs on pearOS: no protocol of our own.
- **`com.apple.ProgressReporting`**: Apple's second listener goes to Foundation's `NSProgressRegistrar` (`initWithQueue:rootFileAccessNode:`, the arbiter's `rootNode`).  Ours does the same; when a Foundation has no such class the registry below is used (and `filecoordinationd SERVICE-NAME`, or `FC_OWN_PROGRESS_ONLY=1`, serves only our registry: the tests of the Dock's Downloads stack).
- 2026-12-24: `tests/filecoordination/fctest` passes 21/21 on the pearOS lab VM (with `fseventsd` running), as on the Mac.
- Not here: `com.apple.FileCoordination.kernel.ipc` (host special port 30, the kernel's dataless-file "nspace" resolver; the Mac's job has it, pearOS has no such kernel part).
- `FC_LOG=1` logs the clients of the arbiter.  Job: `launchd/com.apple.FileCoordination.plist` (root, as on the Mac; both names).  Test: `tests/filecoordination/fctest` (21 checks, run against Apple's daemon on a Mac and against this one).

## Our progress registry (fallback / tests)

The progress registry of pearOS, wire compatible with `com.apple.ProgressReporting` of macOS 26.7.2: Foundation's `NSProgress` publishers (`-publish`) and subscribers (`+addSubscriberForFileURL:withPublishingHandler:`, the Dock's Downloads stack) meet here.  Objective-C on the runtime Foundation, no SDK (`../common/objc-more.h`, `../common/build-objc.sh`).  Evidence: `research/docs/DOCK-SERVICES-2.md` (section 3).

- NSXPC protocol `NSProgressRegistrar` (7 methods; our declaration, Apple's selectors and signatures), callbacks `NSProgressSubscriber` / `NSProgressPublisher`.  A subscriber's completion is answered at once (the Dock waits for it: the call is synchronous), a publisher's with a nil set.
- A publisher goes to every subscriber of its file URL, of the directory that holds it, or of its category, with an object of the registry that passes the subscriber's cancel / pause / resume / prioritize on to the publisher (Apple's subscriber also gets a registry-side proxy) and the publisher's `NSProgressValues`; `isOld` says whether it was there before the subscriber; the publisher's changes and its removal are forwarded; a client that goes away loses its publishers and subscriptions.

Build: `sh build.sh OUTDIR`.  Tested on the Mac VM: Apple's Foundation as subscriber and publisher against this daemon (job `com.pearos.t.fcd`, a LaunchDaemon: Foundation looks the registry up in the system domain) gives the same subscriber messages as Apple's daemon (decoded NSXPC payloads identical but for the UUIDs), probes in `research/tools/dock-services-2`.
