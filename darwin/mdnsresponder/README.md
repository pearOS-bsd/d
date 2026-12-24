# mdnsresponder

The XPC service `com.apple.dnssd.service` of the Mac's mDNSResponder (the `dnssd_getaddrinfo_*` calls of libdns_services, used by Network.framework, CFNetwork and WebKit).  Names: literal addresses, `localhost`, `/etc/hosts`, `*.local` (multicast, asked of the system's Bonjour daemon), unicast DNS with A, AAAA, HTTPS and SVCB records.

The other half of the Mac's mDNSResponder (register, browse, resolve: the `DNSService*` calls on `/var/run/mDNSResponder`) is Apple's own open source as FreeBSD packages it (`bsd/mdnsd`), installed in the image.

## Test
`test/labtest.sh` (lab VM, Apple's client library), `test/xgai.c` (a Mac: ours next to Apple's).  2026-12-24, macOS 26.7.2: for the Mac's own `<name>.local` both give the same addresses; for a `.local` name nobody answers Apple sends no result, ours too (after its three second look).

## Not done
- A multicast request is answered once: a host that appears later is not reported (Apple keeps the query running).
- On darwinator there is no interface list, so this host's own `.local` name gets the IPv4 address of the default route only.
- `com.apple.mDNSResponder.control` and `.log_utility`, encrypted DNS (DoH/DoT), DNSSEC, per-interface and scoped resolvers from configd, caching.
- The FreeBSD daemon behind the socket does not answer `localhost` or the host's own name through `DNSServiceGetAddrInfo`.
