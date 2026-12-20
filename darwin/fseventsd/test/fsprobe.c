/* fsprobe: exercises Apple's real FSEvents client (CoreServices/FSEvents.framework) against whichever fseventsd serves com.apple.FSEvents.
 * Build on a Mac (or CI with an SDK): cc -o fsprobe fsprobe.c -framework CoreServices -framework CoreFoundation
 * Usage: fsprobe info DIR | fsprobe watch DIR SECONDS [SINCE|now] | fsprobe before DIR SECONDS_AGO | fsprobe purge DIR ID
 * Output is line based and identical for both daemons so that the two can be diffed (ids are printed relative, flags raw). */
#include <CoreServices/CoreServices.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

static FSEventStreamEventId base;
static int nev;
static void cb(ConstFSEventStreamRef s, void *info, size_t n, void *paths, const FSEventStreamEventFlags *fl, const FSEventStreamEventId *id)
{
	char **p = paths;
	size_t i;
	for (i = 0; i < n; i++) { { if (getenv("FSPROBE_ABS")) printf("event id %llu flags 0x%x %s\n", (unsigned long long)id[i], fl[i], p[i]); else printf("event id+%lld flags 0x%x %s\n", (long long)id[i] - (long long)base, fl[i], p[i]); } nev++; }
	fflush(stdout);
}

static dev_t devof(const char *p) { struct stat st; if (stat(p, &st)) { perror(p); exit(2); } return st.st_dev; }

int main(int argc, char **argv)
{
	if (argc < 3) return 2;
	if (!strcmp(argv[1], "info")) {
		dev_t d = devof(argv[2]);
		CFUUIDRef u = FSEventsCopyUUIDForDevice(d);
		CFStringRef s = u ? CFUUIDCreateString(0, u) : NULL;
		char b[64] = "(null)";
		if (s) CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
		printf("uuid %s\n", b);
		FSEventStreamEventId a = FSEventsGetCurrentEventId(), c;
		usleep(300000);
		c = FSEventsGetCurrentEventId();
		printf("current id nonzero %d, monotonic %d\n", a != 0, c >= a);
		return 0;
	}
	if (!strcmp(argv[1], "before")) {
		dev_t d = devof(argv[2]);
		FSEventStreamEventId r = FSEventsGetLastEventIdForDeviceBeforeTime(d, CFAbsoluteTimeGetCurrent() - atof(argv[3]));
		printf("lastbefore %llu\n", (unsigned long long)r);
		return 0;
	}
	if (!strcmp(argv[1], "purge")) {
		dev_t d = devof(argv[2]);
		printf("purge result %d\n", (int)FSEventsPurgeEventsForDeviceUpToEventId(d, strtoull(argv[3], 0, 0)));
		return 0;
	}
	if (!strcmp(argv[1], "watch") && argc >= 4) {
		const char *dir = argv[2];
		int secs = atoi(argv[3]);
		FSEventStreamEventId since = kFSEventStreamEventIdSinceNow;
		if (argc > 4 && strcmp(argv[4], "now")) since = strtoull(argv[4], 0, 0);
		base = FSEventsGetCurrentEventId();
		CFStringRef ps = CFStringCreateWithCString(0, dir, kCFStringEncodingUTF8);
		CFArrayRef arr = CFArrayCreate(0, (const void **)&ps, 1, &kCFTypeArrayCallBacks);
		FSEventStreamRef st = FSEventStreamCreate(0, cb, 0, arr, since, 0.2, getenv("FSPROBE_FLAGS") ? (FSEventStreamCreateFlags)strtoul(getenv("FSPROBE_FLAGS"), 0, 0) : (kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagNoDefer));
		dispatch_queue_t q = dispatch_queue_create("fsprobe", 0);
		FSEventStreamSetDispatchQueue(st, q);
		if (!FSEventStreamStart(st)) { printf("start failed\n"); return 1; }
		printf("base %llu\n", (unsigned long long)base);
		printf("started since %s\n", since == kFSEventStreamEventIdSinceNow ? "now" : "id");
		if (since != kFSEventStreamEventIdSinceNow) { FSEventStreamFlushSync(st); printf("history flushed\n"); }
		sleep(1);
		if (getenv("FSPROBE_EXTERNAL")) { int k; for (k = 0; k < secs; k++) { sleep(1); FSEventStreamFlushSync(st); } printf("events %d\n", nev); return 0; }
		char f[1024], g[1024];
		snprintf(f, sizeof f, "%s/fsprobe-a.txt", dir); snprintf(g, sizeof g, "%s/fsprobe-b.txt", dir);
		int fd = open(f, O_CREAT | O_WRONLY, 0644); write(fd, "x", 1); close(fd);
		if (getenv("FSPROBE_GAP")) usleep((useconds_t)(atof(getenv("FSPROBE_GAP")) * 1e6));
		FSEventStreamFlushSync(st);
		printf("flushed after create\n");
		rename(f, g);
		if (getenv("FSPROBE_GAP")) usleep((useconds_t)(atof(getenv("FSPROBE_GAP")) * 1e6));
		FSEventStreamFlushSync(st);
		printf("flushed after rename\n");
		unlink(g);
		FSEventStreamFlushSync(st);
		printf("flushed after unlink\n");
		sleep(secs);
		FSEventStreamStop(st); FSEventStreamInvalidate(st); FSEventStreamRelease(st);
		printf("events %d\n", nev);
		return 0;
	}
	return 2;
}
