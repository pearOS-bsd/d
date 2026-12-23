# containermanagerd

The daemon of the containers for `libsystem_containermanager` (`container_*`), Mach service `com.apple.containermanagerd` (a job of the user).  Done: command 38 (`container_create_or_lookup_app_group_path_by_app_group_identifier`), with the reply of the Mac's containermanagerd.  Every other command: the empty dictionary.  The container code is `../common/mcm.c`, shared with secinitd.  See `docs/development/SECINITD.md` (section 3 and the status list).

Build: `sh build.sh OUTDIR`; `sh gen-tbd.sh` after a new call.  CI: `.github/workflows/containermanagerd.yml`.
