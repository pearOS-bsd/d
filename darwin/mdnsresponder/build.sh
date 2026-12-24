#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/mdnsresponder: Apple's mDNSResponder (upstream/, mDNSResponder-2600.140.3) as a Mach-O program.
#   FreeBSD (llvm21 for ld64.lld): SDK=DIR is the header tree of the open sources (dyld's build makes it; default /root/oss/sdk/usr/include)
#   elsewhere: LD64=path/to/ld64.lld CC=clang SDK=DIR
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O/obj"
[ -n "$CC" ] || { CC=cc; [ -x /usr/local/llvm21/bin/clang ] && CC=/usr/local/llvm21/bin/clang; }	# FreeBSD's own clang has no float.h for this target
LD64="${LD64:-/usr/local/llvm21/bin/ld64.lld}"; SDK="${SDK:-/root/oss/sdk/usr/include}"
# on a Mac (MAC=1, CI): Xcode's clang, SDK and linker; compat/ only where the SDK has nothing
if [ -n "$MAC" ]; then INC="-I$H/compat/front -D__ASSERT_MACROS_DEFINE_VERSIONS_WITHOUT_UNDERSCORES=1"; else
	[ -f "$SDK/stdio.h" ] || { echo "mdnsresponder: no header tree in $SDK (set SDK=)" >&2; exit 1; }
	INC="-nostdlibinc -isystem $H/compat -isystem $SDK -I$H/compat/front"
fi
U="$H/upstream/mDNSResponder"
cc1() { # source object [flags]
	s=$1; o=$2; shift 2
	$CC --target=x86_64-apple-macosx12.0 -fblocks $INC \
		-I"$U/mDNSCore" -I"$U/mDNSShared" -I"$U/mDNSPosix" -I"$U/mDNSShared/utilities" -I"$U/DSO" -I"$U/ServiceRegistration" \
		-I"$U/mDNSShared/dns_objects/base" -I"$U/mDNSShared/dns_objects/utilities" \
		-D__APPLE_USE_RFC_2292 -D_FORTIFY_SOURCE=0 -D__DARWIN_ONLY_UNIX_CONFORMANCE=1 -DHAVE_STRLCPY=1 -DHAVE_IPV6 -D_DARWIN_C_SOURCE -DTARGET_OS_MAC=1 \
		-O1 -w "$@" -c "$s" -o "$O/obj/$o.o"
}
for f in mDNSCore/mDNS mDNSCore/DNSDigest mDNSCore/uDNS mDNSCore/DNSCommon mDNSShared/uds_daemon mDNSShared/ClientRequests mDNSShared/GenLinkedList \
    mDNSShared/PlatformCommon mDNSShared/dnssd_ipc mDNSShared/mDNSDebug mDNSShared/dnssd_clientshim mDNSShared/utilities/mdns_addr_tailq \
    mDNSShared/utilities/misc_utilities mDNSPosix/mDNSUNP; do cc1 "$U/$f.c" "${f##*/}"; done
cc1 "$U/mDNSPosix/mDNSPosix.c" mDNSPosix -DFreeEtcHosts=pear_posix_FreeEtcHosts	# Apple's own is in etchosts.c
cc1 "$U/DSO/dso.c" dso -include sys/param.h
cc1 "$U/DSO/dso-transport.c" dso-transport
cc1 "$U/mDNSPosix/PosixDaemon.c" PosixDaemon -Dudsserver_init=pear_udsserver_init -Dudsserver_idle=pear_udsserver_idle
# Apple's /etc/hosts code is in the Mac's platform file, which needs private frameworks as a whole: that part of it is cut out
{ cat "$H/etchosts_head.h"
  sed -n '/^#define ETCHOSTS_BUFSIZE/,/^mDNSlocal void mDNSMacOSXUpdateEtcHosts(mDNS \*const m)$/p' "$U/mDNSMacOSX/mDNSMacOSX.c"
  sed -n '/^mDNSlocal void mDNSMacOSXUpdateEtcHosts(mDNS \*const m)$/,/^}/p' "$U/mDNSMacOSX/mDNSMacOSX.c" | sed 1,1d | sed '$a\
void pear_etchosts_update(mDNS *m) { mDNSMacOSXUpdateEtcHosts(m); }'
} > "$O/obj/etchosts.c"
cc1 "$O/obj/etchosts.c" etchosts
cc1 "$H/dnssd_front.c" dnssd_front
if [ -n "$MAC" ]; then $CC --target=x86_64-apple-macosx12.0 -o "$O/mdnsresponder" "$O"/obj/*.o
else "$LD64" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/mdnsresponder" "$O"/obj/*.o "$H/libSystem.tbd"; fi
