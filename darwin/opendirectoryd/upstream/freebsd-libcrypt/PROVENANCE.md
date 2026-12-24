# PROVENANCE

FreeBSD libcrypt, unmodified: `lib/libcrypt/{crypt-sha512.c,crypt-sha256.c,misc.c,crypt.h}` of freebsd-src, branch `releng/14.5`
(commit 6883ae722e14b743f10db462bb09a58a26dc4743), https://github.com/freebsd/freebsd-src.
Licences in the file headers (BSD-2-Clause; misc.c BSD-3-Clause; the algorithm of Ulrich Drepper is public domain).

Used by opendirectoryd to check a password against the hash of `/etc/master.passwd`; a Mach-O program cannot use FreeBSD's libcrypt.
The headers they ask for are ours, in `../../crypt-compat` (libSystem prototypes, SHA-2 from CommonCrypto, loaded at run time).
