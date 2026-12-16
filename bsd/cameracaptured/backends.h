#ifndef CAM_BACKENDS_H
#define CAM_BACKENDS_H
#include <stddef.h>
#include "camcore.h"
/* The real parts.  Where they talk to is fixed when the program is built (-DCAM_WS_SOCKET=..., -DCAM_TCCD=..., -DCAM_DEVICE=...):
 * a program that root can start with its own environment must not be told by that environment where WindowServer or tccd is. */
#ifndef CAM_WS_SOCKET
#define CAM_WS_SOCKET "/var/run/WindowServer/WindowServer.sock"
#endif
#ifndef CAM_TCCD
#define CAM_TCCD "/usr/libexec/pearos/tccd"
#endif
#ifndef CAM_DEVICE
#define CAM_DEVICE "/dev/video0"
#endif
#ifndef CAM_WS_EXE
#define CAM_WS_EXE "/usr/local/sbin/WindowServer"    /* the program that must be at the other end of the socket */
#endif
#define CAM_WS_MSG_INDICATOR 59001      /* WindowServer/include/ws_indicator.h */

struct cam_sys {
	int ws_fd;            /* the connection that holds the indicator: -1 when there is none */
	int dev_fd;
};
void cam_sys_init(struct cam_sys *s);
struct cam_ops cam_sys_ops(struct cam_sys *s);
/* the peer of a unix socket: pid and uid; 0 on success */
int cam_peer(int fd, int *pid, unsigned *uid);
int cam_exe_of(int pid, char *out, size_t n);
/* the user a process runs as; 0 on success */
int cam_uid_of(int pid, unsigned *uid);
#endif
