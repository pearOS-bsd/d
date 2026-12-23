# services-inventory

Every launchd job and XPC service of macOS 26.7.2 (884 jobs of `/System/Library/LaunchDaemons` and `LaunchAgents`, 434 XPC services of frameworks and system applications) with a class and the state on pearOS.  The human report, the design of the empty shells and the work order are in `docs/development/SERVICES-INVENTORY.md`.

| file | what |
|---|---|
| `services.tsv` | the machine-readable table (columns below) |
| `summary.json` | counts per kind, class, state, tier and class x state |
| `shell-system.tab`, `shell-user.tab` | every Mach service name of the cloud class that nothing answers yet, as an `emptyshelld` table (system domain: daemons; user domain: agents and XPC services) |
| `build-table.py`, `rules.py`, `state.py` | the generator; `rules.py` = our classification, `state.py` = what pearOS has (reads the job plists of our repositories, origin/main and unmerged feat/fix branches) |
| `special-ports.tsv` | the host and task special ports of xnu, holder on a Mac, state on pearOS |
| `program-wire.tsv` | per daemon file: counts of the strings NSXPCListener / xpc_* service / bootstrap_check_in (read on a Mac) |
| `scan-cache-names.py` | static "who asks for this name": the strings of the dyld shared cache of the Mac |

Columns of `services.tsv`: `tier` (0 done; 1 hit by programs we run; 2 core; 3 common; 4 feature; 5 cloud shell; 6 hardware; 7 works from the dev cache disk), `kind` (daemon, agent, xpc), `class` (core, common, feature, cloud, hardware), `subclass`, `label`, `program` (path on the Mac; for XPC `owner :: executable`), `runas`, `trigger` (RunAtLoad, KeepAlive, on-demand, socket, timer, path, event, disabled), `mach_services` (`;`), `requested_by` (frameworks whose strings contain the name), `n_req`, `hot_clients` (requested by a framework that pearOS programs link), `pearos_state` (ours-real, ours-app, ours-branch, apple-oss-built, apple-cache-disk, stand-in, freebsd-native, absent), `pearos_where`, `shell_profile` (cloud rows), `cost` (S small / M / L: an estimate), `signed_out_mac` (running / idle / not-loaded in `launchctl print system|gui/UID` of a signed-out Mac; empty for XPC services), `wire_static` (nsxpc, xpc-dict, mach, unknown from strings in the daemon file, `program-wire.tsv`; empty = not scanned).

Regenerate (needs the plists copied from a Mac into a scratch directory outside any repository: Apple's files never go into a repository):

    python3 scan-cache-names.py ~/.pear/cxx/dsc /scratch/cachenames.json      # about 1 minute
    python3 build-table.py --mac /scratch/mac --live /scratch/mac --wire program-wire.tsv --cache /scratch/cachenames.json --out .
    sh test/run.sh                                                             # CI test on a synthetic fixture

The classification is a judgement of ours (rules in `rules.py`, ordered; wrong rows are fixed there and the table regenerated); the state is read from the repositories and the stand-in lists in `state.py`.
