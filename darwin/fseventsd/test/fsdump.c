/* fsdump: reads the kernel event stream of /dev/fsevents (FSEVENTS_CLONE) and prints every record decoded; run as root on a Mac to see what the real kernel writes.
 * cc -o fsdump fsdump.c ; sudo ./fsdump SECONDS [-c|-x]   (-c: FSEVENTS_WANT_COMPACT_EVENTS, -x: FSEVENTS_WANT_EXTENDED_INFO)
 * Layout (xnu bsd/vfs/vfs_fsevents.c copy_out_kfse): int32 type, int32 pid, then args (uint16 type, uint16 len, data) ..., uint16 0xb33f. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/types.h>

typedef struct { int8_t *event_list; int32_t num_events; int32_t event_queue_depth; int32_t *fd; } clone_args;
#define FSEVENTS_CLONE _IOW('s', 1, clone_args)
#define FSEVENTS_WANT_COMPACT_EVENTS _IO('s', 101)
#define FSEVENTS_WANT_EXTENDED_INFO _IO('s', 102)
#define FSEVENTS_GET_CURRENT_ID _IOR('s', 103, uint64_t)

int main(int argc, char **argv)
{
	int secs = argc > 1 ? atoi(argv[1]) : 5, dfd = open("/dev/fsevents", O_RDONLY), fd = -1, i;
	int8_t list[16];
	clone_args a;
	if (dfd < 0) { perror("/dev/fsevents"); return 1; }
	for (i = 0; i < 16; i++) list[i] = 1;
	a.event_list = list; a.num_events = 16; a.event_queue_depth = 4096; a.fd = &fd;
	if (ioctl(dfd, FSEVENTS_CLONE, &a) < 0) { perror("clone"); return 1; }
	printf("ioctl FSEVENTS_CLONE = 0x%lx\n", (unsigned long)FSEVENTS_CLONE);
	if (argc > 2 && !strcmp(argv[2], "-c")) ioctl(fd, FSEVENTS_WANT_COMPACT_EVENTS);
	if (argc > 2 && !strcmp(argv[2], "-x")) ioctl(fd, FSEVENTS_WANT_EXTENDED_INFO);
	uint64_t cur = 0; ioctl(fd, FSEVENTS_GET_CURRENT_ID, &cur); printf("current id %llu\n", (unsigned long long)cur);
	time_t end = time(0) + secs;
	static unsigned char buf[65536]; size_t have = 0;
	while (time(0) < end) {
		struct pollfd p = { fd, POLLIN, 0 };
		if (poll(&p, 1, 200) <= 0) continue;
		ssize_t n = read(fd, buf + have, sizeof buf - have);
		if (n <= 0) break;
		have += n;
		size_t pos = 0;
		while (have - pos >= 10) {
			unsigned char *q = buf + pos, *e = buf + have; int32_t type, pid; int done = 0;
			memcpy(&type, q, 4); memcpy(&pid, q + 4, 4); q += 8;
			char line[4096]; int l = snprintf(line, sizeof line, "type %d pid %d", type, pid);
			while (q + 2 <= e) {
				uint16_t at, len; memcpy(&at, q, 2);
				if (at == 0xb33f) { q += 2; done = 1; break; }
				if (q + 4 > e) break; memcpy(&len, q + 2, 2); if (q + 4 + len > e) break;
				unsigned char *d = q + 4;
				if (at == 2 || at == 3) l += snprintf(line + l, sizeof line - l, " | str(len %u) '%s'", len, d);
				else if (len == 4) { int32_t v; memcpy(&v, d, 4); l += snprintf(line + l, sizeof line - l, " | arg%u(4)=0x%x", at, v); }
				else if (len == 8) { uint64_t v; memcpy(&v, d, 8); l += snprintf(line + l, sizeof line - l, " | arg%u(8)=0x%llx", at, (unsigned long long)v); }
				else l += snprintf(line + l, sizeof line - l, " | arg%u(len %u)", at, len);
				q += 4 + len;
			}
			if (!done) break;
			puts(line);
			pos = q - buf;
		}
		memmove(buf, buf + pos, have - pos); have -= pos;
	}
	return 0;
}
