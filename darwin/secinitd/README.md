# secinitd

The daemon that libsecinit (`libsystem_secinit`, `_libsecinit_initializer`) asks for the App Sandbox of a program, wire compatible with the `secinitd` of macOS 26.7.2: Mach service `com.apple.secinitd`, a job of the user (`launchd/com.apple.secinitd.plist`, `@USER@`).  For a program with `com.apple.security.app-sandbox` it reads the entitlements of the signature of the program's file, the bundle identifier of its Info.plist, makes the container `~/Library/Containers/<id>` and the group containers (`../common/mcm.c`, the layout and metadata of containermanagerd), asks the kernel for the sandbox extension tokens and answers with the container path, the profile data, the quarantine flags and the tokens.

The profile data is not Seatbelt bytecode yet (our text form); nothing is enforced.  Not done: the root instance, `com.apple.secinitd.fileoperations`, the migration service.  Protocol, layout, evidence and the status list: `docs/development/SECINITD.md`.

Build: `sh build.sh OUTDIR` (FreeBSD: llvm21; elsewhere `CC=clang LD64=ld64.lld sh build.sh OUTDIR`); `sh gen-tbd.sh` after a new call.  `secinitd -check PROGRAM` shows what the daemon sees in a program.  CI: `.github/workflows/secinitd.yml`.
