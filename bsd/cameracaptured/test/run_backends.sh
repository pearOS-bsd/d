#!/bin/sh
# The real parts of cameracaptured (WindowServer connection, tccd, device) against a fake window server, a fake tccd and a
# fake device: each row of the fails-closed table with real processes and sockets.
cd "$(dirname "$0")/.." || exit 1
T=$(mktemp -d /tmp/camd.XXXXXX); P=0; F=0
trap 'kill $(cat $T/*.pid 2>/dev/null) 2>/dev/null; rm -rf $T' EXIT
ok() { P=$((P+1)); echo "ok   $1"; }
bad() { F=$((F+1)); echo "FAIL $1"; }
check() { if eval "$2"; then ok "$1"; else bad "$1"; fi; }

for v in 0 1 2; do printf '#!/bin/sh\necho "preflight: auth_value %s auth_reason 4"\n' $v > $T/tccd$v; chmod 755 $T/tccd$v; done; cp $T/tccd2 $T/tccd
: > $T/video0
FWS=$(pwd -P)/fakews; WSEXE=$FWS
build() {   # tccd path, device path
	${CC:-cc} -O1 -Wall -std=gnu99 -DCAM_RECHECK_MS=300 -DCAM_WS_EXE="\"$WSEXE\"" -DCAM_WS_SOCKET="\"$T/ws.sock\"" -DCAM_TCCD="\"$1\"" -DCAM_DEVICE="\"$2\"" -DCAM_SOCKET="\"$T/cam.sock\"" \
		-o $T/camd main.c backends.c camcore.c || exit 1
}
start_ws() { : > $T/ws.log; ./fakews $T/ws.sock "$1" $T/ws.log & echo $! > $T/ws.pid; i=0; while ! grep -q ready $T/ws.log && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done; }
stop_ws() { kill $(cat $T/ws.pid) 2>/dev/null; wait $(cat $T/ws.pid) 2>/dev/null; rm -f $T/ws.sock; }
start_camd() { $T/camd & echo $! > $T/camd.pid; i=0; while [ ! -S $T/cam.sock ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done; }
stop_camd() { kill $(cat $T/camd.pid) 2>/dev/null; wait $(cat $T/camd.pid) 2>/dev/null; rm -f $T/cam.sock; }
client() { rm -f $T/c.out; ./camclient $T/cam.sock > $T/c.out 2>&1 & echo $! > $T/c.pid; i=0; while [ ! -s $T/c.out ] && [ $i -lt 60 ]; do sleep 0.1; i=$((i+1)); done; }
dev_held() {   # does the daemon hold the device open?
	if [ -d /proc/$(cat $T/camd.pid)/fd ]; then ls -l /proc/$(cat $T/camd.pid)/fd 2>/dev/null | grep -q video0
	else ino=$(ls -i $T/video0 | awk '{print $1}'); fstat -p $(cat $T/camd.pid) 2>/dev/null | awk -v i=$ino '$4 ~ /^[0-9]+$/ && $6 == i {f=1} END {exit !f}'; fi
}
end_client() { kill $(cat $T/c.pid) 2>/dev/null; wait $(cat $T/c.pid) 2>/dev/null; }

build $T/tccd $T/video0

# 1. everything works: the client is told ok, WindowServer got one request (camera, on), the device is open
start_ws 0; start_camd; client
check "allowed: client gets ok" 'grep -qx ok $T/c.out'
check "allowed: WindowServer got the indicator request (kind 1 on 1, id 59001)" 'grep -q "request id=59001 kind=1 on=1 size=40" $T/ws.log'
check "allowed: device open" dev_held
# 2. the client goes: the device closes and the indicator is withdrawn (connection closed)
end_client; sleep 0.5
check "client gone: device closed" '! dev_held'
check "client gone: indicator withdrawn (off request, then the connection closed)" 'grep -q "on=0" $T/ws.log && grep -q closed $T/ws.log'
stop_camd; stop_ws

# 3. WindowServer dies while the camera is open: the device closes, the client is told, nothing stays open; a new client
#    gets the camera only when a window server answers again
start_ws 0; start_camd; client
check "ws death: client first ok" 'grep -qx ok $T/c.out'
stop_ws; sleep 0.7
check "ws death: the client is told lost" 'grep -qx lost $T/c.out'
check "ws death: device closed" '! dev_held'
client; check "ws gone: a new client is refused (no window server, no session)" 'grep -qx session $T/c.out'
check "ws gone: still no device" '! dev_held'
start_ws 0; client
check "ws back: a new client gets the camera" 'grep -qx ok $T/c.out'
end_client; stop_camd; stop_ws

# 4. WindowServer refuses (1010: the daemon has no entitlement for it): no device
start_ws 1010; start_camd; client
check "ws refuses: indicator" 'grep -qx indicator $T/c.out'
check "ws refuses: no device" '! dev_held'
stop_camd; stop_ws

# 5. TCC says no / unknown: denied, WindowServer not even asked
build $T/tccd0 $T/video0; start_ws 0; start_camd; client
check "tcc denied: denied" 'grep -qx denied $T/c.out'
check "tcc denied: no indicator request" '! grep -q request $T/ws.log'
check "tcc denied: no device" '! dev_held'
stop_camd; stop_ws
build $T/tccd1 $T/video0; start_ws 0; start_camd; client
check "tcc unknown (auth_value 1): denied" 'grep -qx denied $T/c.out'
stop_camd; stop_ws
# tccd missing: denied
build $T/nonexistent $T/video0; start_ws 0; start_camd; client
check "tccd missing: denied" 'grep -qx denied $T/c.out'
check "tccd missing: no indicator request" '! grep -q request $T/ws.log'
stop_camd; stop_ws
# tccd hangs: denied after the timeout
printf '#!/bin/sh\nsleep 30\n' > $T/tccdh; chmod 755 $T/tccdh
build $T/tccdh $T/video0; start_ws 0; start_camd; client
check "tccd hangs: denied" 'sleep 0; i=0; while [ ! -s $T/c.out ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i+1)); done; grep -qx denied $T/c.out'
stop_camd; stop_ws

# 6. the device cannot be opened: the dot is withdrawn again
build $T/tccd $T/missing/video0; start_ws 0; start_camd; client
check "no device: client told device" 'grep -qx device $T/c.out'
check "no device: indicator shown and withdrawn" 'grep -q "on=1" $T/ws.log && grep -q "on=0" $T/ws.log'
stop_camd; stop_ws

# 7. the daemon is killed with the camera open: its descriptors close (the kernel does that), WindowServer sees the connection end
build $T/tccd $T/video0; start_ws 0; start_camd; client
check "kill -9: first ok" 'grep -qx ok $T/c.out'
kill -9 $(cat $T/camd.pid); wait $(cat $T/camd.pid) 2>/dev/null; sleep 0.5
check "kill -9: WindowServer saw the connection close (the dot goes)" 'grep -q closed $T/ws.log'
check "kill -9: the client's connection ended" 'grep -qx closed $T/c.out'
rm -f $T/cam.sock; stop_ws

# 8. who is at the socket: a program that is not the window server (here: the expected executable is another one) is never told
build $T/tccd $T/video0; WSEXE=/usr/local/sbin/WindowServer-not-this; build $T/tccd $T/video0; start_ws 0; start_camd; client
check "wrong peer at the window server socket: indicator" 'grep -qx indicator $T/c.out'
check "wrong peer: no request was sent to it" '! grep -q request $T/ws.log'
check "wrong peer: no device" '! dev_held'
stop_camd; stop_ws; WSEXE=$FWS; build $T/tccd $T/video0

# 9. tccd goes away (or the permission is taken away) while the camera is open: the client loses it, the device closes, the dot goes
printf '#!/bin/sh\n[ -e %s/revoke ] && { echo "preflight: auth_value 0 auth_reason 2"; exit 0; }\n[ -e %s/down ] && exit 1\necho "preflight: auth_value 2 auth_reason 4"\n' $T $T > $T/tccdx; chmod 755 $T/tccdx
build $T/tccdx $T/video0; start_ws 0; start_camd; client
check "recheck: first ok" 'grep -qx ok $T/c.out'
: > $T/down; i=0; while ! grep -qx revoked $T/c.out && [ $i -lt 30 ]; do sleep 0.1; i=$((i+1)); done
check "tccd down while open: the client is told revoked" 'grep -qx revoked $T/c.out'
check "tccd down while open: device closed" '! dev_held'
check "tccd down while open: the dot is withdrawn" 'grep -q "on=0" $T/ws.log'
rm -f $T/down; client; check "tccd back: a new client gets the camera" 'grep -qx ok $T/c.out'
: > $T/revoke; i=0; while ! grep -qx revoked $T/c.out && [ $i -lt 30 ]; do sleep 0.1; i=$((i+1)); done
check "permission taken away while open: revoked, device closed" 'grep -qx revoked $T/c.out && ! dev_held'
rm -f $T/revoke; end_client; stop_camd; stop_ws

echo "cameracaptured backends: $P passed, $F failed"
[ $F -eq 0 ]
