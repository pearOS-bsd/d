# cameracaptured

The only program that may open the camera.  It holds the entitlement `com.apple.private.camera` (the kernel policy `mac_rootless` refuses every other open of the camera nodes, also for root: `darwinator/rootless`, `docs/development/SIP.md`) and fails closed: the device is opened only after

1. the client belongs to the console session (the user that owns the WindowServer socket),
2. TCC allows the client (`tccd -check EXE kTCCServiceCamera` answers `auth_value 2`; unknown, denied, tccd missing or hung = no),
3. WindowServer confirmed the privacy indicator (message 59001 of `WindowServer/include/ws_indicator.h`, over a connection that stays open as long as the camera is; WindowServer refuses a caller without the entitlement and removes the dot when the connection ends).

When the connection to WindowServer ends the device is closed first and every client is dropped; the camera opens again only after a new registration.  When the daemon dies the kernel closes the device and the connection, and the dot goes.  The paths of WindowServer, tccd and the device are fixed at build time (`-DCAM_WS_SOCKET`, `-DCAM_TCCD`, `-DCAM_DEVICE`): root must not be able to point the daemon at a fake.

What is real: the core (`camcore.c`, one test per row of the table in `PRIVACY-INDICATOR.md`), the three backends (tested against a fake WindowServer, a fake tccd and a fake device with real processes and sockets: `test/run_backends.sh`).
What is not: the front that AVFoundation / CoreMediaIO talk to (Apple's XPC service name and messages are not observed yet; the control socket here is a placeholder: connect = lease), the frame transport, `webcamd`, the lock screen check, the check that the peer at the WindowServer socket really is WindowServer, the microphone.

`make check` (any unix).  Build for the image: `make cameracaptured CFLAGS="-O2 -static"`.
