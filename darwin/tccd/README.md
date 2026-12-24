# tccd

The daemon of Transparency, Consent and Control for pearOS, wire compatible with the `tccd` of macOS 26.7.2: Apple's libTCC (TCC.framework: `TCCAccessPreflight`, `TCCAccessRequest`, `TCCAccessCheckAuditToken`, `TCCAccessPreflightWithAuditToken`, the `tcc_server` SPI that SkyLight uses) gets the replies the Mac gives, so `SLSInitialize` and the apps no longer wait for ever on `com.apple.tccd.system`.  Plain C, no Apple header; built on FreeBSD with clang + ld64.lld like `lsd-stub`.  The protocol and the evidence: `research/docs/TCC-WIRE.md`.

- `tccd system`: `com.apple.tccd.system` (root, the system TCC.db).  `tccd` / `tccd user`: `com.apple.tccd` (as the user, `~/Library/Application Support/com.apple.TCC/TCC.db`).  `tccd both`: both in one process (the lab).  `system=NAME` / `user=NAME`: an instance under another name (tests on a Mac).
- `tccd -check PATH SERVICE [DB]`: the decision for an executable without a client (prints its signing identifier, the size of its entitlements and the preflight answer).
- Jobs for the launchd of d: `launchd/com.apple.tccd.system.plist` and `launchd/com.apple.tccd.plist` (`@USER@` = the console user), the Mac's jobs with our program (`/usr/libexec/pearos/tccd`); both start at the first look-up.

Consent prompt: a request with no row, from an application whose Info.plist has the service's purpose string (`NSMicrophoneUsageDescription`, ...), shows a `CFUserNotification` (window of `UserNotificationCenter`) with Apple's header sentence, the purpose string and the buttons `Don't Allow` / `Allow`, as `TCCDRequestContext::presentSynchronousPrompt...` of macOS 26.7.2 does (decompiled); the answer is written to `TCC.db` with auth_reason 2. Test: `sh test/prompt-run.sh`.

Policy (Apple's order): an unknown service name gets `auth_error_code` 2; the entitlement `com.apple.private.tcc.allow` of the subject's code signature allows (auth_reason 11); else a row of the `access` table of TCC.db (Apple's SQLite file and schema, matched by signing identifier or path); else what a Mac answers with no row (unknown for a preflight, a fixed answer for the services with a service policy, for a request the consent alert, else denied).  Management, as `tccutil` and System Settings use it (`TCCAccessSetInternal`, `TCCAccessResetInternal`, `TCCAccessCopyInformation`, `TCCAccessCopyInformationForBundle`): for a client with `com.apple.private.tcc.manager` (everything) or `com.apple.private.tcc.manager.access.{modify,delete,read}` (set, reset, information), the rows are written as Apple writes them (auth_reason 4; a path client gets the designated requirement of its program in `csreq`), TCC.db is made with Apple's schema when it is missing, `com.apple.tcc.access.changed` is posted. A row with a `csreq` counts only for a program that satisfies it (Security.framework). Other functions get `{}`, Apple's answer to a caller it does not serve; every message that has a reply port gets a reply.  Every request is logged on stderr (`tccd: pid ... service: auth_value N auth_reason M`).

Build: `sh build.sh OUTDIR` (FreeBSD: llvm21; elsewhere `CC=clang LD64=ld64.lld sh build.sh OUTDIR`; CI: `.github/workflows/tccd.yml`).  libsqlite3 is linked weakly (from the dyld cache of the Mac).

Tested: on the Mac VM, Apple's libTCC against this daemon (names redirected with `IconServices/test/redirect.c`, probes in `research/tools/tcc/`) gives the same results as Apple's tccd for the same process; on the FreeBSD lab VM our launchd starts both jobs on demand and the Mac's libTCC gets its answers.  `test/mgmt.c` and `test/mac-diff.sh` run the management calls against Apple's tccd and against ours on a Mac: the output is the same (only the system database differs: the Mac's has rows of its own) and the rows of `access` are byte for byte the same.

On pearOS (FreeBSD lab VM, darwinator with OFD locks) Apple's libTCC sets, resets and reads rows through our daemon; TCC.db is created when it is missing. The `bundle` URL of the information reply is asked of LaunchServices with a two second limit.

## Not done
- No prompt for the services without a purpose string key (screen capture, accessibility, folders, Apple events); such a request is denied.
- No responsible-process attribution (a child of Terminal asks as itself), no `do_not_cache`.
- AppleEvents rows with an indirect object, `TCCAccessSetOverride`, expiry (`expired`), MDM policies, `com.apple.tccd.events`.
- A revoke does not terminate the running client.
