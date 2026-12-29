# runningboardd

`com.apple.runningboard` of pearOS (wire: research/docs/RUNNINGBOARD-WIRE.md).

Served: all of `RBSServiceLocalProtocol` of macOS 26.7.2 that a process which is not an extension can use, with the same entitlement checks, replies and errors as Apple's daemon: handshake, handles (by predicate, by key), process names, process states and state monitors, death subscriptions, exit contexts, limitations, assertions (acquire, invalidate, list, end with the target), terminate requests, task name ports, state capture, launch requests, `saveEndowment`.

`sh test/diff.sh` (on a Mac) runs `rbcli`, a client written on Apple's RunningBoardServices, against Apple's daemon and against this one and fails on any difference. 2026-12-24, macOS 26.7.2: 32 calls of a client without entitlements and 40 of an entitled client are identical. The entitled part needs a Mac that runs ad-hoc signed private entitlements (SIP off).

A launch request starts the process as the caller, with the environment of the request and the launch context's arguments after the program's path (checked on pearOS with `LSOpenApplication` and two arguments, 2026-12-29).

## Known gaps

* An assertion changes nothing in the scheduler: no jetsam priority, CPU/GPU role, App Nap or task suspension. These need kernel interfaces darwinator does not have.
* The rules of the assertion domains (`/System/Library/RunningBoard`) are not read: domain attributes are not validated, only the roles and webkit entitlements are checked. Duration and condition attributes do not expire an assertion, and no expiry warning is sent.
* Extensions and XPC services: `hostProcessForInstance`, `infoPlistResultForInstance`, `busyExtensionInstancesFromSet` give what the Mac gives a process that is not an extension.
* Predicates: by pid, pid list, job label, bundle identifier, executable path, user, identity, handle, not/any/all. Predicates on LaunchServices application type, service name, extension point and platform match nothing. Apple's daemon enumerates the processes it manages; this one enumerates all processes.
* `saveEndowment` is accepted and not stored; launch replies carry no managed endpoints and no assertion identifier.
* A process that ends without ever being looked at has no handle and no exit status; exit contexts carry no exit status.
