# The Open and Save panel service

`com.apple.appkit.xpc.openAndSavePanelService`: the view service behind `NSOpenPanel` / `NSSavePanel`.

* `service/`: our own program, an XPC bundle (`sh service/build.sh OUTDIR`). Written from what Apple's service of
  macOS 26.7.2 does; how it talks to the program is in `docs/development/OPEN-SAVE-PANELS.md`.
* `launchd/`: the job. Its `Program` is still Apple's bundle (copied from the Mac's files by `macdeps`), the default.

The panel's interface (sidebar, file browser, buttons) is not in the service: it is `NSRemoteSavePanel` /
`NSRemoteOpenPanel` of AppKit and FinderKit, here as on a Mac.

To try ours on a running system: copy the bundle to `/usr/libexec/pearos/xpcservices/`, point `Program` and
`ProgramArguments` of the job at the executable in it and reload the job.
