/* A client of cameracaptured: connects, prints the answer, and holds the lease until it is killed or the daemon closes it.
 * usage: camclient SOCKET */
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

int main(int argc, char **argv)
{
	if (argc != 2) return 2;
	struct sockaddr_un sa; memset(&sa, 0, sizeof sa); sa.sun_family = AF_UNIX; strncpy(sa.sun_path, argv[1], sizeof sa.sun_path - 1);
	int fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
	if (connect(fd, (struct sockaddr *)&sa, sizeof sa)) { printf("noconnect\n"); return 1; }
	char b[64]; struct pollfd pf = { fd, POLLIN, 0 };
	if (poll(&pf, 1, 8000) <= 0) { printf("timeout\n"); return 1; }
	ssize_t g = recv(fd, b, sizeof b - 1, 0); if (g <= 0) { printf("closed\n"); return 1; }
	b[g] = 0; printf("%s\n", b); fflush(stdout);
	if (strcmp(b, "ok")) return 1;
	for (;;) {                                                       /* the lease */
		g = recv(fd, b, sizeof b - 1, 0);
		if (g <= 0) { printf("closed\n"); return 0; }
		b[g] = 0; printf("%s\n", b); fflush(stdout);
	}
}
