#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# logd, on FreeBSD: sh build.sh OUTDIR HDRS LIBDISPATCH -> OUTDIR/logd
#   HDRS: the header work directory of pearOS-bsd/libdispatch tools/build.sh; LIBDISPATCH: a checkout of pearOS-bsd/libdispatch.
# The firehose server is Apple's libfirehose_server (libdispatch, Apache-2.0), compiled from that checkout.
set -e
H=$(cd "$(dirname "$0")" && pwd); W=$(cd "$2" && pwd); R=$(cd "$3" && pwd); mkdir -p "$1"; O=$(cd "$1" && pwd)
U=$R/upstream/libdispatch
CC=${CC:-/usr/local/llvm21/bin/clang}; LD=${LD64:-/usr/local/llvm21/bin/ld64.lld}
I=$W/dyld-sdk/usr/include; C=$W/libcxx-cfg; RES=$($CC --print-resource-dir)/include
B=$O/obj; mkdir -p $B/inc/dispatch $B/inc/os $B/mig
cp $U/dispatch/*.h $U/private/*.h $B/inc/dispatch/
cp $U/os/*.h $B/inc/os/
sh $R/tools/headers.sh $W $B/inc
for d in $U/src/protocol.defs $U/src/firehose/firehose.defs $U/src/firehose/firehose_reply.defs; do
	n=$(basename $d .defs)
	$CC -E -x c -undef -D__MIGCOM__ -D__x86_64__ --target=x86_64-apple-macosx14.0 -nostdinc -I$B/inc -I$U/src -I$I -I$W/xnu/osfmk $d | $W/build/mig/migcom -novouchers \
		-header $B/mig/$n.h -user $B/mig/${n}User.c -server $B/mig/${n}Server.c -sheader $B/mig/${n}Server.h
done
COMMON="--target=x86_64-apple-macosx14.0 -nostdinc -I$H/include -isystem $C/avail -isystem $C -isystem $RES -isystem $B/inc -isystem $I
 -I$B/mig -I$U -I$U/private -I$U/src -include $C/dyld_prelude.h -include $R/src/pear_config.h -DHAVE_CONFIG_H=1 -DDYLD_EXCLAVEKIT_UNAVAILABLE= -DDYLD_DRIVERKIT_UNAVAILABLE=
 -ffreestanding -include stdatomic.h -DXNU_PLATFORM_MacOSX -D__DARWIN_NON_CANCELABLE=1 -DDISPATCH_USE_DTRACE=0 -DOS_ATOMIC_CONFIG_MEMORY_ORDER_DEPENDENCY=1 -DPRIVATE=1
 -DDISPATCH_SEND_ACTIVITY_IN_MSGV=1 -DFIREHOSE_SERVER=1 -DOS_FIREHOSE_SPI=1 -fblocks -I$R/src/include -D__PTHREAD_EXPOSE_INTERNALS__ -fdollars-in-identifiers
 -fno-stack-protector -D_FORTIFY_SOURCE=0 -Os -w -Wno-incompatible-pointer-types -Wno-int-conversion"
PRE="-ffreestanding -include stdatomic.h -include mach/sync_policy.h -include mach/mach_time_private.h -include sys/kdebug_private.h -include mach/mach_eventlink_types.h -include bank/bank_types.h -include sys/persona.h -include pthread/priority_private.h -include mach/mach_voucher.h"
$CC $PRE $COMMON -std=gnu11 -c $U/src/firehose/firehose_server.c -o $B/firehose_server.o
$CC $PRE $COMMON -fobjc-runtime=macosx-14.0 -fno-objc-arc -c $U/src/firehose/firehose_server_object.m -o $B/firehose_server_object.o
for f in firehoseServer firehose_replyUser; do $CC $PRE $COMMON -std=gnu11 -c $B/mig/$f.c -o $B/mig_$f.o; done
for f in "$H"/*.c; do $CC $PRE $COMMON -std=gnu11 -c "$f" -o $B/$(basename "$f" .c).o; done
"$LD" -arch x86_64 -platform_version macos 14.0 14.0 -e _main -undefined dynamic_lookup -o "$O/logd" $B/*.o -L"$H" -lSystem -lobjc
echo "built: $O/logd"
