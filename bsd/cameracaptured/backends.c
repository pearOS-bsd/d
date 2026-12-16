#define _GNU_SOURCE
#include "backends.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#ifdef __FreeBSD__
#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/ucred.h>
#include <sys/user.h>
#endif

void cam_sys_init(struct cam_sys *s) { memset(s, 0, sizeof *s); s->ws_fd = -1; s->dev_fd = -1; }

int cam_peer(int fd, int *pid, unsigned *uid)
{
#ifdef __FreeBSD__
	struct xucred cr; socklen_t l = sizeof cr;
	if (getsockopt(fd, 0, LOCAL_PEERCRED, &cr, &l) != 0 || cr.cr_version != XUCRED_VERSION) return -1;
	*pid = cr.cr_pid; *uid = cr.cr_uid; return 0;
#else
	struct ucred cr; socklen_t l = sizeof cr;
	if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cr, &l) != 0) return -1;
	*pid = cr.pid; *uid = cr.uid; return 0;
#endif
}

int cam_exe_of(int pid, char *out, size_t n)
{
#ifdef __FreeBSD__
	int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, pid }; size_t l = n;
	return sysctl(mib, 4, out, &l, NULL, 0) == 0 ? 0 : -1;
#else
	char p[64]; snprintf(p, sizeof p, "/proc/%d/exe", pid);
	ssize_t r = readlink(p, out, n - 1); if (r <= 0) return -1; out[r] = 0; return 0;
#endif
}

int cam_uid_of(int pid, unsigned *uid)
{
#ifdef __FreeBSD__
	int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, pid }; struct kinfo_proc kp; size_t l = sizeof kp;
	if (sysctl(mib, 4, &kp, &l, NULL, 0) != 0 || l != sizeof kp || kp.ki_pid != pid) return -1;
	*uid = kp.ki_uid; return 0;
#else
	char p[64]; struct stat st; snprintf(p, sizeof p, "/proc/%d", pid);
	if (stat(p, &st) != 0) return -1;
	*uid = st.st_uid; return 0;
#endif
}

/* ---- the console session: the camera belongs to the user whose WindowServer it is (the owner of its socket) ---- */
static int sys_session_ok(void *x, int pid)
{
	struct stat st; unsigned uid; (void)x;
	if (stat(CAM_WS_SOCKET, &st) != 0) return 0;                  /* no window server: no session */
	if (cam_uid_of(pid, &uid) != 0) return 0;                     /* the client went, or cannot be looked at */
	return st.st_uid == uid;
}

/* ---- TCC: tccd -check EXE kTCCServiceCamera; only "auth_value 2" (allowed) counts ---- */
static int sys_tcc_allowed(void *x, int pid)
{
	char exe[1024]; int p[2]; (void)x;
	if (cam_exe_of(pid, exe, sizeof exe) != 0 || pipe(p) != 0) return -1;     /* the executable of that very pid, now */
	pid_t k = fork();
	if (k < 0) { close(p[0]); close(p[1]); return -1; }
	if (k == 0) {
		dup2(p[1], 1); close(p[0]); close(p[1]);
		int nul = open("/dev/null", O_RDWR); if (nul >= 0) { dup2(nul, 0); dup2(nul, 2); }
		char *av[] = { (char *)CAM_TCCD, (char *)"-check", exe, (char *)"kTCCServiceCamera", NULL };
		char *ev[] = { NULL };
		execve(CAM_TCCD, av, ev); _exit(127);
	}
	close(p[1]);
	char buf[2048]; size_t n = 0; int timed_out = 0;
	for (;;) {
		struct pollfd pf = { p[0], POLLIN, 0 };
		int r = poll(&pf, 1, 5000);
		if (r == 0) { timed_out = 1; break; }
		if (r < 0 && errno == EINTR) continue;
		if (r < 0) break;
		ssize_t g = read(p[0], buf + n, sizeof buf - 1 - n);
		if (g <= 0) break;
		n += (size_t)g; if (n >= sizeof buf - 1) break;
	}
	close(p[0]); buf[n] = 0;
	if (timed_out) kill(k, SIGKILL);
	int st = 0; while (waitpid(k, &st, 0) < 0 && errno == EINTR) ;
	if (timed_out || !WIFEXITED(st) || WEXITSTATUS(st) != 0) return -1;     /* tccd missing, crashed or hung: not allowed */
	const char *q = strstr(buf, "preflight: auth_value ");
	return q && q[22] == '2' && (q[23] == ' ' || q[23] == '\n') ? 1 : 0;
}

/* ---- the indicator: a connection to WindowServer that stays open as long as the camera is ---- */
static int ws_call(int fd, int on)
{
	uint8_t m[0x28]; memset(m, 0, sizeof m);
	uint32_t bits = 0x1513, size = 0x28, one = 1, id = CAM_WS_MSG_INDICATOR, kind = 1, o = (uint32_t)on;     /* the layout of ws_indicator.h */
	memcpy(m, &bits, 4); memcpy(m + 4, &size, 4); memcpy(m + 8, &one, 4); memcpy(m + 12, &one, 4); memcpy(m + 20, &id, 4);
	memcpy(m + 0x20, &kind, 4); memcpy(m + 0x24, &o, 4);
	if (send(fd, m, sizeof m, MSG_NOSIGNAL) != (ssize_t)sizeof m) return -1;
	struct pollfd pf = { fd, POLLIN, 0 };
	int r; do r = poll(&pf, 1, 2000); while (r < 0 && errno == EINTR);
	if (r <= 0) return -1;                                          /* no answer: no */
	uint8_t rep[0x100]; ssize_t g = recv(fd, rep, sizeof rep, 0);
	if (g < 0x24) return -1;
	uint32_t rc; memcpy(&rc, rep + 0x20, 4);
	return rc == 0 ? 0 : (int)rc;
}

static int sys_indicator(void *x, int on)
{
	struct cam_sys *s = x;
	if (on) {
		if (s->ws_fd < 0) {
			struct sockaddr_un sa; memset(&sa, 0, sizeof sa); sa.sun_family = AF_UNIX; strncpy(sa.sun_path, CAM_WS_SOCKET, sizeof sa.sun_path - 1);
			int fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
			if (fd < 0) return -1;
			if (connect(fd, (struct sockaddr *)&sa, sizeof sa) != 0) { close(fd); return -1; }
			fcntl(fd, F_SETFD, FD_CLOEXEC);
			/* who is at the other end?  Only the window server of this session: its executable is the one built in and it runs
			 * as the owner of the socket file.  Anything else (a program that took the socket path) never learns that a camera is in use. */
			int wp; unsigned wu; char we[1024]; struct stat st;
			if (cam_peer(fd, &wp, &wu) != 0 || cam_exe_of(wp, we, sizeof we) != 0 || strcmp(we, CAM_WS_EXE) != 0 ||
			    stat(CAM_WS_SOCKET, &st) != 0 || st.st_uid != wu) { close(fd); return -1; }
			s->ws_fd = fd;
		}
		int r = ws_call(s->ws_fd, 1);
		if (r != 0) { close(s->ws_fd); s->ws_fd = -1; return r ? r : -1; }
		return 0;
	}
	if (s->ws_fd >= 0) { ws_call(s->ws_fd, 0); close(s->ws_fd); s->ws_fd = -1; }       /* closing the connection withdraws the dot in any case */
	return 0;
}

static int sys_dev_open(void *x)
{
	struct cam_sys *s = x;
	int fd = open(CAM_DEVICE, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) return -1;
	s->dev_fd = fd; return 0;
}
static void sys_dev_close(void *x) { struct cam_sys *s = x; if (s->dev_fd >= 0) { close(s->dev_fd); s->dev_fd = -1; } }

struct cam_ops cam_sys_ops(struct cam_sys *s)
{
	struct cam_ops o = { s, sys_session_ok, sys_tcc_allowed, sys_indicator, sys_dev_open, sys_dev_close };
	return o;
}
