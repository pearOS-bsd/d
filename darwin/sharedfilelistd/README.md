# sharedfilelistd

The daemon behind `LSSharedFileList`: recent items, the Finder sidebar's lists, servers, projects, for the user who
runs it. Same Mach service, NSXPC protocol, `.sfl4` files and change notification as macOS 26.7.2; the protocol and
the classes on the wire are in the repository `CoreServices` (`SharedFileList/SFLWire.h`), which builds beside this one.

    sh build.sh OUT          # on a Mac
    sh ../../../CoreServices/SharedFileList/test/run.sh out     # both ways against Apple's framework and daemon

Install: the binary as `/System/Library/CoreServices/sharedfilelistd` with `launchd/com.apple.coreservices.sharedfilelistd.plist`
in `/System/Library/LaunchAgents`.

Not done: `exportStoreToPath` (Apple's sfltool only), security scoped bookmarks and the sandbox checks of clients,
the designated requirement of an application's recent documents, migration from the preference files of older systems,
volume events (FavoriteVolumes takes the mounted volumes when it is read).
