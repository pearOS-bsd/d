# launchd for pearOS

A Mach-O program (built on FreeBSD with `clang` and `ld64.lld`, linked against the libSystem of the Mac at run time; no Apple header or file in this directory) that serves the bootstrap port of the system, the way the launchd of a Mac does.

- It makes a port and sets it with `task_set_special_port(TASK_BOOTSTRAP_PORT)`. The kernel module notes that a task of uid 0 did it, and from then on every task that asks for its bootstrap port gets a send right to this port (without a launchd, the kernel answers as a launchd that has no services).
- It receives the XPC requests of libxpc (`CPX@`, version 5: look-up `0xcf`, `0x324` and `0x325` for the services by name, `0x12d`), prints them and answers. For now: `{}` for `0xcf`, `{"error": ESRCH}` for the services it does not have; for `com.apple.cfprefsd.daemon` it answers with a port (not enough yet for the real cfprefsd to start).
- Wire format found so far: a port in an XPC dictionary is the type word `0xd000` with no data, and the right travels as a port descriptor of the complex message, in the order of the values. The look-up answer has the keys `port` and `non-launching`.

Build: `make` (needs the llvm21 package). Run (as root, with `kern.darwinator.dyld=1`): `./launchd &`.

Next: the check-in of a daemon (the service gets the receive right), starting the daemons from the plists of `/System/Library/LaunchDaemons` on demand, `launchctl`, and the start from the boot scripts of pearOS.

## The services

- **Bootstrap look-up and check-in** (libxpc: the ids `0xcf`, `0x324`, `0x325`): `{"port": <send right>}` for a service that exists, `{"error": ESRCH}` for the others.  Every answer has the id `0x20000000` (libxpc checks it), comes from a sender that the kernel reports as pid 1, and carries `req_pid` and `rec_execcnt` of the requester (libxpc checks them when the answer comes from user 0).
- **`com.apple.bsd.dirhelper`**: the per-user directories of libsystem_coreservices (`confstr(_CS_DARWIN_USER_DIR / _TEMP_DIR / _CACHE_DIR)`), for any user: `/var/folders/<2>/<30>/{0,T,C}/<suffix>/`.  The name is the base-32 encoding (alphabet `0123456789_bcdfghjklmnpqrstvwxyz`, most significant bits first) of the 20 bytes `FFFFEEEE-DDDD-CCCC-BBBB-AAAA` + uid (the compatibility UUID of the uid) + uid, all big endian; checked against the names that the library asks for (root: `zz/zyxvpxvq6csfxvn_n0000000000000`).  The routines: `0xb86d` (make the user's directory and `0`, `T`, `C`) and `0xb872` (make the directory of a process in one of them, the suffix being its bundle id; the answer has the path).  The owner is read from the audit token of the request.

`mkfolders.sh` makes the directories of root and nobody at the start, so the first program does not have to wait for the service.

`lookuptest NAME` asks the bootstrap port for a service (what `bootstrap_look_up` of a program does); `lookuptest NAME stop` stops itself first, to attach a debugger.

## Jobs from property lists (2026-11-26)
An argument that ends in `.plist` is a job in the format of the Mac's `/System/Library/LaunchDaemons` / `LaunchAgents`: `Label`, `ProgramArguments` (or `Program`), `MachServices` (the names exist from the start and messages wait in the port until the program checks in; `HideUntilCheckIn` keeps a name out of look-ups until then), `RunAtLoad` (else the job starts at the first look-up of one of its names, like the Mac's on-demand launch), `UserName` (started through `chroot -u user -g gid -G gid /`, which stays in the foreground with the job's pid; check-ins for the job's names are accepted from that user's processes). A job whose program exited gets a new port at the next look-up and is started again.
Checked on the ISO test VM: `lsd` and `iconservicesagent` start on demand as the user when the Dock first looks them up, `iconservicesd` at load.
Also read (2026-11-29): `EnvironmentVariables` (added to launchd's environment), `XPC_SERVICE_NAME` = the label (as the Mac's launchd sets it), `StandardOutPath` / `StandardErrorPath` (opened for append), `KeepAlive` (true, or a dictionary whose `SuccessfulExit` says after which exits it starts again), `ThrottleInterval` (a job starts again at most every 10 seconds unless it says otherwise, as on the Mac). Each job's pid is in `/var/run/pearos-jobs/<label>.pid`, for runningboardd; it is removed when the job ends. Every child that ends is reaped (the receive waits at most a second), so no job stays a zombie; a job without `KeepAlive` starts again at the next look-up. XML entities in strings are decoded.
Fixed 2026-11-29: `daemon -u` detached at once, so launchd restarted user jobs every second. On the ISO, ControlCenter, the Dock and usernoted piled up until darwinator's kqueue table was full and every new Mach-O process died.

Not yet: `bootstrap_check_in` from a program started as a job (our Dock's `com.apple.dock.server`): libxpc refuses it in the process without sending anything (cause not found).

Fixed 2026-11-30: the receive buffer was 8 KB. A 9608-byte XPC message (id `0x40000320`) did not fit; with `MACH_RCV_LARGE` the kernel keeps such a message queued (as XNU does), so every receive returned `MACH_RCV_TOO_LARGE`, launchd spun at 100% CPU and never served the ports behind it in its set. On the ISO this left the Dock without icons or running applications, and ControlCenter and Spotlight without answers. The buffer is now 64 KB; a larger message is received into a 1 MB buffer and dropped, with the line `launchd: dropped a message of ...`. darwinator 416c231 also destroys a message that does not fit when the receiver did not ask for `MACH_RCV_LARGE`, as XNU does.

## XPC services by bundle identifier (2026-12-05, Quick Look)
A look-up with `type` 5 (`xpc_connection_create(name)` of a service that lives in a bundle: the requester's pid is the `handle`) finds a job whose label and Mach service name are the bundle identifier (job plists in `darwin/quicklook/launchd` and `darwin/viewbridge/launchd`; the programs are Apple's own, from the Mac's files through macdeps) and starts it on demand as the job's user, like a Mach service.  The service then asks launchd two things that libxpc traps without:
- `0x2c7` (`xpc_copy_bootstrap`, `{type 5, handle: its pid, self: true}`): `{"bootstrap": {...}, "creator": 32 bytes}`, the creator being the audit token of the process whose look-up started the instance (ViewBridge's `+[NSViewServiceApplication learnHostPID]` takes the host's pid from it);
- `0x2ce` (`{type 6, self: true}`): `{"identifier": the bundle identifier, "xpcservice-dict": the XPCService dictionary of the bundle's Info.plist}`; the job plist carries that dictionary as its `XPCService` key (booleans and strings).
The job's exit status is logged (`launchd: the job ... exited, status N`: the status word of wait4, exit(69) is `0x4500`).  Up to 64 jobs and 99 programs/plists on the command line.
