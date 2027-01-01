# launchd for pearOS

A Mach-O program (built on FreeBSD with `clang` and `ld64.lld`, linked against the libSystem of the Mac at run time; no Apple header or file in this directory) that serves the bootstrap port of the system, the way the launchd of a Mac does.

- It makes a port and sets it with `task_set_special_port(TASK_BOOTSTRAP_PORT)`. The kernel module notes that a task of uid 0 did it, and from then on every task that asks for its bootstrap port gets a send right to this port (without a launchd, the kernel answers as a launchd that has no services).
- It receives the XPC requests of libxpc (`CPX@`, version 5: look-up `0xcf`, `0x324` and `0x325` for the services by name, `0x12d`), prints them and answers. For now: `{}` for `0xcf`, `{"error": ESRCH}` for the services it does not have; for `com.apple.cfprefsd.daemon` it answers with a port (not enough yet for the real cfprefsd to start).
- Wire format found so far: a port in an XPC dictionary is the type word `0xd000` with no data, and the right travels as a port descriptor of the complex message, in the order of the values. The look-up answer has the keys `port` and `non-launching`.

Build: `make` (needs the llvm21 package). Run (as root, with `kern.darwinator.dyld=1`): `./launchd &`.

Next: the check-in of a daemon (the service gets the receive right), starting the daemons from the plists of `/System/Library/LaunchDaemons` on demand, `launchctl`, and the start from the boot scripts of pearOS.

## The services

- **Bootstrap look-up and check-in** (libxpc: the ids `0xcf`, `0x324`, `0x325`): `{"port": <send right>}` for a service that exists, `{"error": ESRCH}` for the others.  Every answer has the id `0x20000000` (libxpc checks it), comes from a sender that the kernel reports as pid 1, and carries `req_pid` and `rec_execcnt` of the requester (libxpc checks them when the answer comes from user 0).
- **`com.apple.bsd.dirhelper`**: the per-user directories of libsystem_coreservices (`confstr(_CS_DARWIN_USER_DIR / _TEMP_DIR / _CACHE_DIR)`), for any user: `/var/folders/<2>/<30>/{0,T,C}/<suffix>/`.  The name is the base-32 encoding (alphabet `0123456789_bcdfghjklmnpqrstvwxyz`, most significant bits first) of the 20 bytes `FFFFEEEE-DDDD-CCCC-BBBB-AAAA` + uid (the compatibility UUID of the uid) + uid, all big endian; checked against the names that the library asks for (root: `zz/zyxvpxvq6csfxvn_n0000000000000`).  The routines: `0xb86d` (make the user's directory and `0`, `T`, `C`) and `0xb872` (make the directory of a process in one of them, the suffix being its bundle id; the answer has the path).  `0xb86e` (exit when idle) is answered with success. `0xb870` takes a fileport of a file and makes, from the mount point of its volume, `.TemporaryItems/folders.<uid>/TemporaryItems` (which 0), `.Trashes/<uid>` (1) or `.TemporaryItems/folders.<uid>` (2); the first level is root's with mode 01311, the others the sender's with 0700. The owner is read from the audit token of the request.

`mkfolders.sh` makes the directories of root and nobody at the start, so the first program does not have to wait for the service.

`lookuptest NAME` asks the bootstrap port for a service (what `bootstrap_look_up` of a program does); `lookuptest NAME stop` stops itself first, to attach a debugger.

## Jobs from property lists (2026-11-26)
An argument that ends in `.plist` is a job in the format of the Mac's `/System/Library/LaunchDaemons` / `LaunchAgents`: `Label`, `ProgramArguments` (or `Program`), `MachServices` (the names exist from the start and messages wait in the port until the program checks in; `HideUntilCheckIn` keeps a name out of look-ups until then), `RunAtLoad` (else the job starts at the first look-up of one of its names, like the Mac's on-demand launch), `UserName` (started through `chroot -u user -g gid -G gid /`, which stays in the foreground with the job's pid; check-ins for the job's names are accepted from that user's processes). A job that ended keeps its ports (next section).
Checked on the ISO test VM: `lsd` and `iconservicesagent` start on demand as the user when the Dock first looks them up, `iconservicesd` at load.
Also read (2026-11-29): `EnvironmentVariables` (added to launchd's environment), `XPC_SERVICE_NAME` = the label (as the Mac's launchd sets it), `StandardOutPath` / `StandardErrorPath` (opened for append), `KeepAlive` (true, or a dictionary whose `SuccessfulExit` says after which exits it starts again), `ThrottleInterval` (a job starts again at most every 10 seconds unless it says otherwise, as on the Mac). Each job's pid is in `/var/run/pearos-jobs/<label>.pid`, for runningboardd; it is removed when the job ends. Every child that ends is reaped (the receive waits at most a second), so no job stays a zombie; a job without `KeepAlive` starts again at the next look-up. XML entities in strings are decoded.
Fixed 2026-11-29: `daemon -u` detached at once, so launchd restarted user jobs every second. On the ISO, ControlCenter, the Dock and usernoted piled up until darwinator's kqueue table was full and every new Mach-O process died.

`bootstrap_check_in` from a program started as a job works (the note of 2026-11-26 that libxpc refused it was wrong: the Dock built on FreeBSD never called it, `<servers/bootstrap.h>` of the SDK repository was a stub that returned 1102; fixed there 2026-12-13).

Fixed 2026-11-30: the receive buffer was 8 KB. A 9608-byte XPC message (id `0x40000320`) did not fit; with `MACH_RCV_LARGE` the kernel keeps such a message queued (as XNU does), so every receive returned `MACH_RCV_TOO_LARGE`, launchd spun at 100% CPU and never served the ports behind it in its set. On the ISO this left the Dock without icons or running applications, and ControlCenter and Spotlight without answers. The buffer is now 64 KB; a larger message is received into a 1 MB buffer and dropped, with the line `launchd: dropped a message of ...`. darwinator 416c231 also destroys a message that does not fit when the receiver did not ask for `MACH_RCV_LARGE`, as XNU does.

## XPC services by bundle identifier (2026-12-05, Quick Look)
A look-up with `type` 5 (`xpc_connection_create(name)` of a service that lives in a bundle: the requester's pid is the `handle`) finds a job whose label and Mach service name are the bundle identifier (job plists in `darwin/quicklook/launchd` and `darwin/viewbridge/launchd`; the programs are Apple's own, from the Mac's files through macdeps) and starts it on demand as the job's user, like a Mach service.  The service then asks launchd two things that libxpc traps without:
- `0x2c7` (`xpc_copy_bootstrap`, `{type 5, handle: its pid, self: true}`): `{"bootstrap": {...}, "creator": 32 bytes}`, the creator being the audit token of the process whose look-up started the instance (ViewBridge's `+[NSViewServiceApplication learnHostPID]` takes the host's pid from it);
- `0x2ce` (`{type 6, self: true}`): `{"identifier": the bundle identifier, "xpcservice-dict": the XPCService dictionary of the bundle's Info.plist}`; the job plist carries that dictionary as its `XPCService` key (booleans and strings).
The job's exit status is logged (`launchd: the job ... exited, status N`: the status word of wait4, exit(69) is `0x4500`).  Up to 128 jobs and 299 programs/plists on the command line (2026-12-23: was 64 and 99; the image already has about 65 job plists and the keychain jobs, secd and securityd, were next).  `test/many-jobs.sh LAUNCHD LOOKUPTEST [N]` loads N (120) plists: the old launchd read 32 of them and logged `cannot read the job`, this one reads all and a look-up of the last service starts the last job (lab VM, 2026-12-23).

## A job whose program is missing (2026-12-05, ISO 18)
Apple's own programs (ViewBridgeAuxiliary, QuickLookUIService ...) come from the cache disk of macdeps, and a disk made before they were added does not have them.  The jobs were loaded all the same, their Mach services existed from the start, and a look-up handed out a port that nobody would ever read: the Cocoa Finder waited for ever in a ViewBridge request (no menu bar, no desktop; darwinator logged `ulock ... lost wakeup`).
- `job_load` checks that the program (`ProgramArguments[0]` / `Program`, when absolute) is there and executable (`access(X_OK)`); if not, it logs `launchd: job LABEL not loaded: no program PATH` and registers nothing, so a look-up of its names fails at once (`NOT FOUND`, the client gets `ESRCH`), as on a system without the service.  The programs are put in place (macdeps, rc script `wsbsd_macdeps`) before launchd starts, so the check at load time is the right moment.  A name that is also on the command line for a stand-in (`lsd-stub NAME`) stays with the stand-in.
- A spawn that fails, or a job that exits with a failure before it checked in any name: `job_fail_ports` destroys the ports of its names (the requests that wait in them die with them, and the reply right of each of them with it: the client gets an error instead of waiting for ever) and makes them again, so the next look-up starts the job again; a look-up whose start failed is answered `NOT FOUND`.  A job that checked in keeps its names (a normal exit).

## One instance per job (2026-12-10, two Docks)
A job has at most one process, as on the Mac: `job_start` of launchd-842 (Apple's open source, `src/core.c`) begins with `if (job_active(j)) { "Already started"; return; }` (`job_active`: the pid is valid, or a Mach service of the job is still active), and a throttled respawn is a timer, not a second start.
Here the start of a job came from three places (RunAtLoad, the KeepAlive restart in `reap`, a look-up of one of its names) and none of them looked at the pid.  The look-up took the dead port of a claimed name for "the job ended" and started the job; after a Dock exit (a crash, `pkill -9`, `exit(1)` of the Dock when the icon agent is dead) the KeepAlive instance was already starting and had not checked in, so a look-up of `com.apple.dock.fullscreen` (or `.server`, `.spaces` ...) started a second Dock.  Two Docks draw over each other (reflections above and below the tiles, faded widgets) and the second one's unbound context takes the clicks.
Now: `job_start` returns with `launchd: the job LABEL runs already (pid N), not started again` when the job has a pid; the look-up restarts a job only when its pid is gone, otherwise it hands out a new port for the dead one and logs `launchd:   the port of NAME is dead, the job runs (pid N): no second instance` (the Mac's launchd gets the receive right back by the port-destroyed notification; a `HideUntilCheckIn` name stays not found until the check-in).
Test (on a pearOS system with the desktop up, as root; `lookuptest` from `make lookuptest`): `sh darwin/launchd/test/one-instance.sh ./lookuptest 3` kills the Dock three times and asks launchd for its names from many processes while the new Dock starts; it fails when two Docks run 25 s later (the launchd before this change: FAIL 2 Docks in the first round, the launchd after it: PASS in all three).  CI (`.github/workflows/launchd.yml`) builds `launchd` and `lookuptest` and checks the script; the run-time test needs the Mach side of the ISO.


## Timers and LaunchAgents (2026-12-31)
Both launchds read `StartInterval` and `StartCalendarInterval` (a dictionary or an array). As on macOS (measured on 26.7.2 and 27.0):
- a time that comes while the job runs is missed, nothing is queued; `StartInterval` counts from the end of the run; `ThrottleInterval` (10 s) applies;
- after a sleep or a step of the clock a calendar job runs once, the next time is taken from now;
- a calendar dictionary is matched as `com.apple.cts` matches it (`-[NSCalendar nextDateAfterDate:matchingComponents:options:]`), not as `launchd.plist(5)` or launchd-842 say: a unit finer than the coarsest given one is its minimum (`{Hour 3}` is 03:00 once a day), `Weekday` removes `Day` and `Month`, a bad value drops its key only (rules in `caltime.h`; `test/calendar.py check` compares them with 1803 answers of Foundation, `test/calendar.txt`);
- `Disabled` jobs are not loaded.

A directory on the command line is loaded as a folder of property lists. After `-g UID` (or `-u UID`) its jobs are that user's LaunchAgents: they run as the user whatever `UserName` says, get its `HOME` / `USER` / `LOGNAME`, open their own `StandardOutPath` / `StandardErrorPath`, and `HostSpecialPort` is ignored. pearOS loads `/Library/LaunchAgents` and `~/Library/LaunchAgents` of the account on screen when the Mach stack starts (iso `boot/wsbsd_macstack`). There is no `launchctl`: a new plist is read at the next start of the stack. `test/timers.sh` checks all of it on pearOS; `pid1/test/timers.sh` the same for process 1 (with `KeepAlive` `PathState`, `QueueDirectories` and cron).

## Process 1 (`pid1/`, 2026-12-25)

`pid1/` is `/sbin/launchd`: a static FreeBSD program (no Mach-O, no cache disk) that is process 1: boot tasks from `/System/Library/xpc/launchd.plist`, daemons from `/System/Library/LaunchDaemons` (those with `MachServices` are left to the program above, installed as `/usr/libexec/pearos/launchd-mach`), ttys, reaping, single user, shutdown.  Design and the rc inventory: docs `development/LAUNCHD-PID1.md`; the boot files are in iso `launchd/`.  `make -C pid1`, `sh pid1/test/dryrun.sh pid1/launchd` (FreeBSD).

## A killed job comes back on the same port (2026-12-29, apps stopped opening)

A killed `runningboardd` was not started again and no application opened until a reboot: the Dock still held a send right to the old port, the port had died with the job, and nothing looked the name up again. A Mac never shows that to a client: launchd.plist(5), `MachServices`: the port "is recycled, thus leaving clients to remain oblivious to the demand nature of the job"; the Mac's runningboardd job has no `KeepAlive`, only demand. Seen on macOS 26.7.2 (`test/demand.sh . mac`): after `kill -9` of the job the client's right is not a dead name, the job does not run until a message is sent on it, the message starts a new instance, a look-up gives the same port.

Here: at check-in launchd asks for the receive right back (`MACH_NOTIFY_PORT_DESTROYED`, darwinator), gets it with the queued messages when the job ends, and starts the job when a message waits in the port (`demand_tick`, within a second, not sooner than `ThrottleInterval`). `ResetAtClose` in a `MachServices` entry keeps the old behaviour (the port dies), as on the Mac; `com.apple.iohideventsystem` of the fixed list too.

The programs of the command line (`notifyd`, `wsbridge`, `lsd-stub`, `carender-stub`, `hid-stub`, `svc-stub`) were never started again. They are jobs now: started at load, again after a failed exit (`ThrottleInterval` 10), and the names they check in are theirs.

`test/demand.sh DIR` (pearOS, root) and `test/demand.sh DIR mac` check it. Checked in a live desktop (dv26 image with the new module and launchd): every running job was killed and came back, and after killing runningboardd the Dock opened Notes and Maps (stock image: nothing opens).

## One launchd for the whole run (`-l`, 2027-01-01)

`launchd -l WORDS...` does not serve anything: it sends the words to the launchd of the system, which loads them as it
would from its own command line (directories, property lists, programs, `-s` / `-u` / `-g`).  What is loaded already
(same label, or the same command line) stays as it is.  Root only.  This is not Apple's protocol: it stands where
`launchctl bootstrap` is on a Mac.

The Mac window server needs it: the window server and the HID event system it hosts register with the launchd started
at boot, so that launchd has to stay.  The login window then has input, and the session's services are added to the
same launchd (iso `boot/macdesktop`, `boot/wsbsd_macstack`).
