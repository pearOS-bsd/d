# mDNSResponder

On pearOS images the Mac programs use `darwin/mdnsresponder` (Apple's source built as a Mach-O program); this package is the fallback for a system without the Mach stack.

Bonjour and DNS service discovery for the programs of the Mac.  The daemon is Apple's own open source (apple-oss-distributions/mDNSResponder, Apache-2.0 / BSD-3-Clause)
as FreeBSD packages it (`pkg install mDNSResponder`: `/usr/local/sbin/mdnsd`); nothing is built here.  libSystem's `dns_sd` calls of a Mach-O program connect to the
Unix socket `/var/run/mDNSResponder`, FreeBSD's daemon listens on `/var/run/mdnsd`: the image links the one to the other (iso: `rc.d/wsbsd_mdns`).

`check/`: a Mach-O program (no Apple header) that registers a service and browses for it through libSystem.  Run on pearOS 2026-12-01: without the daemon
`DNSServiceRegister` gives -65563 (service not running); with it the service is registered and found.  `check/gai.c` resolves names as a Mac program does (`getaddrinfo`, `DNSServiceGetAddrInfo`).

2026-12-15: unicast names work through the daemon, but `getaddrinfo` found nothing until darwinator translated the control messages of `sendmsg` (branch `fix/scm-rights`: the dns_sd client passes a socket with `SCM_RIGHTS` for every operation on a shared connection).  Open: `localhost` through `DNSServiceGetAddrInfo` and the machine's own `<host>.local` get no answer (Apple's daemon also answers from `/etc/hosts`; FreeBSD's build does not).  Not tested: other machines on the network.
