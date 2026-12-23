#!/bin/sh
# Lab test on the FreeBSD VM (darwinator): our launchd starts mdnsresponder at the first look-up of com.apple.dnssd.service, and Apple's
# client of libdns_services (dnssdgai, from the dyld cache) asks it for host names.
#   sh labtest.sh DIR     DIR has out/mdnsresponder, out/dnssdgai, launchd/*.plist; LAUNCHD=dir with launchd and notifyd (default /root/ccbuild/tccdtest/dout)
D=${1:-.}; L=${LAUNCHD:-/root/ccbuild/tccdtest/dout}; J=/tmp/mdnst-jobs
kldstat -q -m darwinator || kldload /root/darwinator/darwinator.ko
sysctl kern.darwinator.dyld=1 kern.darwinator.two_volumes=2 >/dev/null
# the system's name service that the Mac's libinfo (getaddrinfo) reaches: the mDNSResponder package through /var/run/mDNSResponder
service mdnsd onestatus >/dev/null 2>&1 || service mdnsd onestart >/dev/null 2>&1
[ -e /var/run/mDNSResponder ] || ln -s mdnsd /var/run/mDNSResponder
grep -q pear-hosts-test.example /etc/hosts || echo "10.9.8.7 pear-hosts-test.example" >> /etc/hosts
[ -r /tmp/mdns-lab-launchd.pid ] && kill -9 $(cat /tmp/mdns-lab-launchd.pid) 2>/dev/null; pkill -9 mdnsresponder; sleep 1
rm -rf $J; mkdir -p $J
for j in $D/launchd/*.plist; do sed -e "s|/usr/libexec/pearos/mdnsresponder|$D/out/mdnsresponder|" -e "s|<string>-v</string>||" $j > $J/${j##*/}; done
(cd /tmp; nohup $L/launchd/launchd $L/notifyd/notifyd $J/*.plist > /tmp/mdns-lab.log 2>&1 & echo $! >/tmp/mdns-lab-launchd.pid)
sleep 3
for h in pear-hosts-test.example localhost; do echo "== $h (both families, HTTPS scheme)"; timeout 30 $D/out/dnssdgai $h 0 _443._https 4; done
echo "== localhost IPv4 only"; timeout 30 $D/out/dnssdgai localhost 1 - 3
echo "== nx-pear-test.example (no such name)"; timeout 40 $D/out/dnssdgai nx-pear-test.example 0 - 4
echo "== www.freebsd.org (needs the network of the VM)"; timeout 40 $D/out/dnssdgai www.freebsd.org 0 - 6
echo "== launchd log"; head -20 /tmp/mdns-lab.log
pgrep -l mdnsresponder
