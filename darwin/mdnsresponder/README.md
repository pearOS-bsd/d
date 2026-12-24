# mdnsresponder

Apple's mDNSResponder, built from its open source (`upstream/`, mDNSResponder-2600.140.3, Apache-2.0) as a Mach-O program and run by
the launchd of `d` as `/usr/sbin/mDNSResponder`, job `com.apple.mDNSResponder.reloaded`, like on a Mac.  It does all name look-ups and
Bonjour of Mac programs:

| who asks | how | code |
|---|---|---|
| libsystem_dnssd, getaddrinfo (libinfo), `dns-sd` | socket `/var/run/mDNSResponder` | Apple's `uds_daemon.c` |
| Network.framework, CFNetwork, WebKit (`dnssd_getaddrinfo_*`) | Mach service `com.apple.dnssd.service` (XPC) | ours, `dnssd_front.c`, which starts the daemon's own client requests |

The core and the platform layer are Apple's `mDNSCore`, `mDNSShared` and `mDNSPosix` (the macOS platform file needs private frameworks
as a whole).  The `/etc/hosts` code is cut by `build.sh` out of Apple's `mDNSMacOSX.c`.  `/etc/hosts` and `/etc/resolv.conf` are read
again when they change.

Apple's XPC server (`dnssd_server.c`) does not compile from the open source: `dnssd_private.h`, libmdns and CoreUtils are not published.
The wire format is read from Apple's `dnssd_xpc.[ch]` and `dnssd_server.c`.

## Test
`test/labtest.sh` on the lab VM (10 checks; Apple's client library from the dyld cache for the XPC side).  `test/dnssdgai.c`, `test/gai.c`
and `test/xgai.c` run on a Mac against Apple's daemon.  2026-12-25, macOS 26.7.2 against pearOS: same answers for `localhost` (A, AAAA,
LocalOnly), unicast names with their HTTPS record, CNAME chains, and no result for a name that does not exist.  The Mac VM had no IPv6
route, so it gave no AAAA records where the lab VM did.

## Not done
- `com.apple.mDNSResponder.control` and `.log_utility`, `mDNSResponderHelper`.
- Encrypted DNS (DoH/DoT), DNSSEC, per-interface and scoped resolvers from configd (servers come from `/etc/resolv.conf`).
- HTTPS records of `/etc/hosts` names are asked of the DNS server.
- Sleep proxy, `need_encryption`, tracker data, signed results.
- On darwinator the interface list is partial: this host's own `<name>.local` was not checked.
