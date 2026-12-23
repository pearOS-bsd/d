# emptyshelld: the generic empty shell for cloud and account services

Services that talk to a cloud we do not have (iCloud, the Apple Account, Apple Push, Find My, Siri, telemetry, MDM ...) must still **exist** on pearOS: the same launchd label, the same Mach service names, the same check-in, and the answer of a signed-out or offline Mac, so that Apple's clients show their own empty state (never data we invented, never "no such service").  The role stays for a future Pear Cloud.  The full design, the list of services and the evidence rules are in `docs/development/SERVICES-INVENTORY.md`.

`emptyshelld TABLE [-v]` is the first version: one process, one Mach service per line of the table.

```
# NAME            MODE   KEY=TYPE:VALUE ...        (TYPE: s string, i int64, b bool)
com.apple.example.service   reply  state=s:signed-out  count=i:0  signedIn=b:0
com.apple.example.oneway    none
```

* `reply`: every message that wants a reply gets a dictionary with exactly the keys of the line (none = the empty dictionary).
* `none`: the connection is accepted and never answered.
* `-v`: prints every message with the service name (libxpc's description): how the real clients are observed, so a line can be given real keys with evidence.

Scope of this version: **plain XPC dictionary protocols**.  Services whose clients speak NSXPC (an archived invocation in the dictionary) or MIG get a second program next (decode the selector, answer with nil / empty / NSError of the signed-out Mac); the profile column of `darwin/services-inventory/services.tsv` says which.

Build: `sh build.sh OUTDIR` (clang + ld64.lld, libSystem only, no SDK).  Job: a launchd plist with one `MachServices` key per name and `ProgramArguments` = `emptyshelld TABLE`.

Test (lab VM or any pearOS system, root): `sh test/lab.sh LAUNCHD EMPTYSHELLD CLIENT` with `test/client.c` built the same way.  It starts its own private launchd (a second launchd does not take the system's bootstrap port, only its children use it), serves three names (reply with keys, empty reply, never answers) and checks what a client gets.  Lab VM 2026-12-23: 4 of 4 runs PASS.

Found on the way: `xpcstub` sent its reply to the message object instead of the connection (`xpc_dictionary_get_remote_connection`), so libxpc trapped (SIGILL) on the first message that wants a reply; fixed there too.
