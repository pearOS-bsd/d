# ViewBridgeAuxiliary

The XPC service of `ViewBridge.framework` through which a program and a view service find each other.

* `ViewBridgeAuxiliary.c`: our program (`sh build.sh OUTDIR`). Like Apple's it loads ViewBridge and runs
  `ViewBridgeAuxiliaryMain`; the service itself is in the framework.
* `launchd/`: the job. Its `Program` is still Apple's (from the Mac's files), the default.

See `docs/development/OPEN-SAVE-PANELS.md`.
