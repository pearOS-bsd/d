# containermanagerd

The daemon of the containers for `libsystem_containermanager` (`container_*`), Mach service `com.apple.containermanagerd` (a job of the user).  Done, with the replies of the Mac's containermanagerd: command 38 (`container_create_or_lookup_app_group_path_by_app_group_identifier`), 39 (the query behind the lookups of data containers, classes 2, 4, 6, 9, 11, and group containers, class 7; the reply set is made with `container_frozenset_create` of libsystem_containermanager) and 32 (persona strings).  A program gets its own data container and the groups of its entitlement.  Every other command: the empty dictionary.  The container code is `../common/mcm.c`, shared with secinitd.  See `docs/development/SECINITD.md` (section 3 and the status list).

Build: `sh build.sh OUTDIR`; `sh gen-tbd.sh` after a new call.  `sh test/mac.sh OUT` (on a Mac): Apple's library against Apple's daemon and against ours, 39 equal lines.  CI: `.github/workflows/containermanagerd.yml`.
