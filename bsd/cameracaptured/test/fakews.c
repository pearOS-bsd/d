/* A fake window server for the tests: answers the indicator request with the code given, logs what it sees.
 * usage: fakews SOCKET RC LOGFILE */
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

int main(int argc, char **argv)
{
	if (argc != 4) return 2;
	uint32_t rc = (uint32_t)strtoul(argv[2], NULL, 0);
	FILE *lg = fopen(argv[3], "a"); if (!lg) return 2; setvbuf(lg, NULL, _IOLBF, 0);
	struct sockaddr_un sa; memset(&sa, 0, sizeof sa); sa.sun_family = AF_UNIX; strncpy(sa.sun_path, argv[1], sizeof sa.sun_path - 1);
	int ls = socket(AF_UNIX, SOCK_SEQPACKET, 0); unlink(argv[1]);
	if (bind(ls, (struct sockaddr *)&sa, sizeof sa) || listen(ls, 8)) return 1;
	fprintf(lg, "ready\n");
	int fds[16], n = 0;
	for (;;) {
		struct pollfd pf[17]; pf[0] = (struct pollfd){ ls, POLLIN, 0 };
		for (int i = 0; i < n; i++) pf[1 + i] = (struct pollfd){ fds[i], POLLIN, 0 };
		if (poll(pf, (nfds_t)n + 1, -1) < 0) continue;
		for (int i = n - 1; i >= 0; i--) if (pf[1 + i].revents) {
			uint8_t m[0x100]; ssize_t g = recv(fds[i], m, sizeof m, 0);
			if (g <= 0) { fprintf(lg, "closed\n"); close(fds[i]); fds[i] = fds[--n]; continue; }
			uint32_t id, kind, on; memcpy(&id, m + 20, 4); memcpy(&kind, m + 0x20, 4); memcpy(&on, m + 0x24, 4);
			fprintf(lg, "request id=%u kind=%u on=%u size=%zd\n", id, kind, on, g);
			uint8_t r[0x24]; memset(r, 0, sizeof r); uint32_t sz = sizeof r; memcpy(r + 4, &sz, 4); memcpy(r + 0x20, &rc, 4);
			if (send(fds[i], r, sizeof r, 0) < 0) perror("send");
		}
		if (pf[0].revents & POLLIN) { int c = accept(ls, NULL, NULL); if (c >= 0 && n < 16) fds[n++] = c; else if (c >= 0) close(c); }
	}
}
