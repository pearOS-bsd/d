# WebKit's XPC services (job plists)

`launchd/com.apple.WebKit.{WebContent,Networking,GPU}.plist`: the jobs of the three XPC services of `WebKit.framework/Versions/A/XPCServices`.  Each has `_MultipleInstances` in its
XPCService dictionary (the keys are those of WebKit's `Info-OSX.plist`), so the launchd of this repository (darwin/launchd) starts one process per `xpc_connection_create` and
gives each its own port (test: `darwin/launchd/test/multi-instance.sh`).  The programs are the real ones of the Mac's files (macdeps); the bundles are not in the dyld cache.
`@USER@` is replaced by the console user, as in the Quick Look jobs.
