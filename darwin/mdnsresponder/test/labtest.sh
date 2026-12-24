#!/bin/sh
# Lab test on the FreeBSD VM (darwinator): our launchd runs Apple's mDNSResponder and Mac programs ask it, both ways: the socket
# /var/run/mDNSResponder (getaddrinfo, dns_sd: gai, dnssdcheck of bsd/mdnsd/check) and com.apple.dnssd.service (dnssdgai, Apple's
# client library from the dyld cache).
#   sh labtest.sh DIR     DIR has mdnsresponder, dnssdgai, gai, dnssdcheck; LAUNCHD=dir with launchd and notifyd
D=${1:-.}; L=${LAUNCHD:-/root/ccbuild/tccdtest/dout}; J=/tmp/mdnst-jobs; fail=0
H=pear-hosts-test.example
kldstat -q -m darwinator || kldload /root/darwinator/darwinator.ko
sysctl kern.darwinator.dyld=1 kern.darwinator.two_volumes=2 >/dev/null
pkill -x mdnsd; rm -f /var/run/mDNSResponder
cp /etc/hosts /tmp/mdnst-hosts.bak
rm -rf $J; mkdir -p $J
sed "s|/usr/sbin/mDNSResponder|$D/mdnsresponder|" "$(dirname "$0")/../launchd/com.apple.mDNSResponder.plist" > $J/com.apple.mDNSResponder.plist
(cd /tmp; nohup $L/launchd/launchd $L/notifyd/notifyd $J/*.plist > /tmp/mdnst-lab.log 2>&1 & echo $! > /tmp/mdnst-launchd.pid)
sleep 3
want() { # pattern, label, command...
	p=$1; n=$2; shift 2
	out=$(timeout 60 "$@" 2>&1)
	if echo "$out" | grep -q -- "$p"; then echo "ok   $n"; else echo "FAIL $n"; echo "$out" | sed 's/^/     /'; fail=1; fi
}
echo "10.9.8.7 $H" >> /etc/hosts; sleep 1
grep -qE "^127.0.0.1[[:space:]]+localhost" /etc/hosts || printf "127.0.0.1\tlocalhost\n::1\t\tlocalhost\n" >> /etc/hosts; sleep 1
want "DNSServiceGetAddrInfo: 127.0.0.1" "socket: localhost" $D/gai localhost
want "DNSServiceGetAddrInfo: 10.9.8.7" "socket: a line added to /etc/hosts" $D/gai $H
want "DNSServiceGetAddrInfo: [0-9]" "socket: unicast name" $D/gai pearos.xyz
want "dnssdcheck: ok" "socket: register and browse" $D/dnssdcheck
want "addr=10.9.8.7" "xpc: /etc/hosts" $D/dnssdgai $H 0 - 3
want "neg=3" "xpc: localhost HTTPS suppressed" $D/dnssdgai localhost 0 _443._https 3
want "addr=127.0.0.1" "xpc: localhost" $D/dnssdgai localhost 0 _443._https 3
want "actual=web.geo.freebsd.org. " "xpc: CNAME chain" $D/dnssdgai www.freebsd.org 0 - 6
want "^result type=5 " "xpc: HTTPS record" $D/dnssdgai pearos.xyz 0 _443._https 6
out=$(timeout 60 $D/dnssdgai nx-pear-test.pearos.xyz 0 - 6)
if echo "$out" | grep -q "^result"; then echo "FAIL xpc: no such name gives no result"; fail=1; else echo "ok   xpc: no such name gives no result"; fi
cp /tmp/mdnst-hosts.bak /etc/hosts
kill -9 $(cat /tmp/mdnst-launchd.pid); pkill -9 -x mdnsresponder; rm -f /var/run/mDNSResponder; ln -s mdnsd /var/run/mDNSResponder
exit $fail
