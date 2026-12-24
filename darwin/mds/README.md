# mds

pearOS replacement for the Mac's Spotlight server `mds` (job `com.apple.metadata.mds`, Mach/XPC services `com.apple.metadata.mds`, `.legacy`, `.xpcs`, `.cachedelete`).
Apple's real `Metadata.framework` (MDQuery, MDItem, MDConfig) talks to it unchanged.  Goal: the whole of Apple's mds, 1:1; this is the first slice.  Evidence, wire, full item list with status: `docs/development/MDS.md` (docs repository).

## What runs today
- XPC listener on `com.apple.metadata.mds`: `GetClientPort` (reply: send right to the raw MIG port), `SetLanguages`, `openQuery` (answered; the result stream starts, not finished).
- Raw MIG on that port and on `.legacy`: 14009 `mdsCopyStoreAttributes`, 14012 `mdsCopyStorePaths` (plist bytes in the `md03` format, `mdplist.h`, byte-identical to Apple's encoder).
- Per volume `<mount>/.Spotlight-V100/VolumeConfiguration.plist` and `Store-V2/<UUID>/` (our own index files are NOT Apple's format yet).
- `mdutil -a -s` (Apple's) against it prints what the Mac prints.
- File name and basic attribute queries, `FetchItems` / `FetchAttributes` (Apple's `mdfind` and `mdls` give the Mac's output on the test trees), live updates from `fseventsd`.
- On a booted system: the stores are the root, the data volume and the other disks; `/System/Volumes/Data` (the root mounted again) is walked once, the firmlinked folders belong to the data store.  The index is in memory and is built beside the queries (they answer with what is indexed so far).
- In the image (`iso/build.sh`): the jobs `com.apple.fseventsd` and `com.apple.metadata.mds`; Finder's search field and Spotlight (Command-Space) ask it with `MDQuery`.

- Importers run in `mdworker` (job `com.apple.mdworker.shared`), which speaks Apple's `mds` / `mdworker_shared` protocol (`mdwire.h`, MDS.md 3.7): Apple's `mds` can drive it, and our `mds` can drive Apple's worker.

## Build and test
    sh build.sh OUT                       # FreeBSD VM: clang + ld64.lld; CI: CC=clang LD64=ld64.lld
    cc -fblocks -o plist_test test/plist_test.c -framework CoreFoundation -lobjc && ./plist_test     # on a Mac: encoder against Apple's
    MDCFG=mdcfg MDUTIL=... MDFIND=... sh test/vm-run.sh OUT     # lab VM: Apple's client against our daemon; expected output of the Mac: test/expected-apple.txt
