#define _GNU_SOURCE
/* cameracaptured: the only program that may open the camera (entitlement com.apple.private.camera, see mac_rootless).
 * A client connects to the control socket and stays connected as long as it uses the camera; the connection is its lease.
 * This control socket is a placeholder: the front that AVFoundation / CoreMediaIO speak to (Apple's XPC service and its
 * messages) is not written, and there is no frame transport yet.  What is real: the checks, their order and the failing closed.
 * usage: cameracaptured [-s SOCKET] */
#include "backends.h"
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>

#ifndef CAM_SOCKET
#define CAM_SOCKET "/var/run/cameracaptured.sock"
#endif

#ifndef CAM_RECHECK_MS
#define CAM_RECHECK_MS 2000     /* while a client holds the camera, session and TCC are asked again this often */
#endif

static const char *const why[] = { "ok", "session", "denied", "indicator", "device", "busy" };

int main(int argc, char **argv)
{
	const char *path = CAM_SOCKET;
	if (argc == 3 && !strcmp(argv[1], "-s")) path = argv[2];
	signal(SIGPIPE, SIG_IGN);
	struct sockaddr_un sa; memset(&sa, 0, sizeof sa); sa.sun_family = AF_UNIX;
	if (strlen(path) >= sizeof sa.sun_path) return 2;
	strcpy(sa.sun_path, path);
	int ls = socket(AF_UNIX, SOCK_SEQPACKET, 0);
	unlink(path);
	mode_t old = umask(0); int b = bind(ls, (struct sockaddr *)&sa, sizeof sa); umask(old);     /* every user may ask; the answer comes from the checks */
	if (ls < 0 || b != 0 || listen(ls, 16) != 0) { perror("cameracaptured: listen"); return 1; }

	struct cam_sys sys; cam_sys_init(&sys);
	struct cam_ops ops = cam_sys_ops(&sys);
	struct cam cam; cam_init(&cam, &ops);
	int cfd[CAM_MAXCLIENTS], cpid[CAM_MAXCLIENTS], nc = 0;

	for (;;) {
	again:;
		struct pollfd pf[CAM_MAXCLIENTS + 2]; int n = 0;
		pf[n++] = (struct pollfd){ ls, POLLIN, 0 };
		pf[n++] = (struct pollfd){ sys.ws_fd, POLLIN, 0 };                 /* a negative descriptor is ignored */
		for (int i = 0; i < nc; i++) pf[n++] = (struct pollfd){ cfd[i], POLLIN, 0 };
		if (poll(pf, (nfds_t)n, nc > 0 ? CAM_RECHECK_MS : -1) < 0) { if (errno == EINTR) continue; return 1; }

		if (sys.ws_fd >= 0 && (pf[1].revents & (POLLHUP | POLLERR | POLLIN))) {
			/* nothing is ever sent on this connection except replies; data or a hangup mean the window server went */
			char t; ssize_t g = recv(sys.ws_fd, &t, 1, MSG_PEEK | MSG_DONTWAIT);
			if (g == 0 || (g < 0 && errno != EAGAIN && errno != EINTR) || (pf[1].revents & (POLLHUP | POLLERR))) {
				fprintf(stderr, "cameracaptured: the window server is gone: the camera is closed\n");
				close(sys.ws_fd); sys.ws_fd = -1;
				cam_indicator_lost(&cam);
				for (int i = 0; i < nc; i++) { (void)!write(cfd[i], "lost", 4); close(cfd[i]); }
				nc = 0;
				continue;
			}
		}
		for (int i = 0; i < nc; ) {                                         /* a client that went: its lease ends */
			struct pollfd *p = &pf[2 + i];
			if (p->revents & (POLLHUP | POLLERR | POLLIN)) {
				char t; ssize_t g = recv(cfd[i], &t, 1, MSG_DONTWAIT);
				if (g == 0 || (g < 0 && errno != EAGAIN && errno != EINTR) || (p->revents & (POLLHUP | POLLERR))) {
					cam_detach(&cam, cpid[i]); close(cfd[i]); cfd[i] = cfd[nc - 1]; cpid[i] = cpid[nc - 1]; nc--;
					goto again;                                             /* the table is rebuilt on the next round */
				}
			}
			i++;
		}
		if (nc > 0) {                                                       /* the permission may have gone while the camera is open */
			int gone[CAM_MAXCLIENTS], k = cam_recheck(&cam, gone, CAM_MAXCLIENTS);
			for (int j = 0; j < k && j < CAM_MAXCLIENTS; j++)
				for (int i = 0; i < nc; i++) if (cpid[i] == gone[j]) { (void)!write(cfd[i], "revoked", 7); close(cfd[i]); cfd[i] = cfd[nc - 1]; cpid[i] = cpid[nc - 1]; nc--; break; }
			if (k) goto again;
		}
		if (pf[0].revents & POLLIN) {
			int fd = accept(ls, NULL, NULL);
			if (fd < 0) continue;
			int pid; unsigned uid; int code;
			if (nc >= CAM_MAXCLIENTS) code = CAM_E_BUSY;
			else if (cam_peer(fd, &pid, &uid) != 0) code = CAM_E_DENIED;
			else { (void)uid; code = cam_attach(&cam, pid); }
			char msg[32]; int l = snprintf(msg, sizeof msg, "%s", why[code]);
			(void)!write(fd, msg, (size_t)l);
			if (code == CAM_OK) { cfd[nc] = fd; cpid[nc] = pid; nc++; } else close(fd);
		}
	}
}
