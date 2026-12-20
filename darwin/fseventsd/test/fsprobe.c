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
#include <sys/types.h>
#include <sys/time.h>

static FSEventStreamEventId base;
static int nev;
static void cb(ConstFSEventStreamRef s, void *info, size_t n, void *paths, const FSEventStreamEventFlags *fl, const FSEventStreamEventId *id)
{
	char **p = paths;
	size_t i;
	for (i = 0; i < n; i++) { { if (getenv("FSPROBE_ABS")) printf("event id %llu flags 0x%x %s\n", (unsigned long long)id[i], fl[i], p[i]); else printf("event id+%lld flags 0x%x %s\n", (long long)id[i] - (long long)base, fl[i], p[i]); } nev++; }
	fflush(stdout);
}

/* the file operations of the scenario: done directly (on a Mac the kernel makes the events), or through fsfeed FEED (pearOS until darwinator emits events: it does the operation and writes the record) */
static void op(const char *what, const char *a, const char *b)
{
	const char *feed = getenv("FSPROBE_FEED"), *tool = getenv("FSPROBE_FEEDTOOL");
	char cmd[2400];
	if (feed && tool) {
		if (!strcmp(what, "create")) { snprintf(cmd, sizeof cmd, "%s %s create %s && %s %s write %s", tool, feed, a, tool, feed, a); system(cmd); }
		else if (!strcmp(what, "mv")) { snprintf(cmd, sizeof cmd, "%s %s mv %s %s", tool, feed, a, b); system(cmd); }
		else { snprintf(cmd, sizeof cmd, "%s %s %s %s", tool, feed, what, a); system(cmd); }
		return;
	}
	if (!strcmp(what, "create")) { int fd = open(a, O_CREAT | O_WRONLY, 0644); write(fd, "x", 1); close(fd); }
	else if (!strcmp(what, "mv")) rename(a, b);
	else if (!strcmp(what, "rm")) unlink(a);
	else if (!strcmp(what, "mkdir")) mkdir(a, 0755);
	else if (!strcmp(what, "rmdir")) rmdir(a);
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
	if (!strcmp(argv[1], "ops") && argc >= 5) {	/* fsprobe ops DIR SECONDS "create:a ln:a:b mv:a:b rm:a sleep:1.5 ..." : a stream on DIR (FileEvents) and the operations done in this process */
		const char *dir = argv[2]; char *list = strdup(argv[4]), *tok, *sv = NULL;
		base = FSEventsGetCurrentEventId();
		CFStringRef ps = CFStringCreateWithCString(0, dir, kCFStringEncodingUTF8);
		CFArrayRef arr = CFArrayCreate(0, (const void **)&ps, 1, &kCFTypeArrayCallBacks);
		FSEventStreamRef st = FSEventStreamCreate(0, cb, 0, arr, kFSEventStreamEventIdSinceNow, 0.2, kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagNoDefer);
		FSEventStreamSetDispatchQueue(st, dispatch_queue_create("fsprobe", 0));
		if (!FSEventStreamStart(st)) { printf("start failed\n"); return 1; }
		sleep(1);
		for (tok = strtok_r(list, " ", &sv); tok; tok = strtok_r(NULL, " ", &sv)) {
			char op_[16], a[512] = "", b[512] = "", pa[1100], pb[1100]; int n = sscanf(tok, "%15[^:]:%511[^:]:%511s", op_, a, b);
			snprintf(pa, sizeof pa, "%s/%s", dir, a); snprintf(pb, sizeof pb, "%s/%s", dir, b);
			if (!strcmp(op_, "flush")) FSEventStreamFlushSync(st);
			else if (!strcmp(op_, "sleep")) usleep((useconds_t)(atof(a) * 1e6));
			else if (!strcmp(op_, "create")) { int fd = open(pa, O_CREAT | O_WRONLY, 0644); write(fd, "x", 1); close(fd); }
			else if (!strcmp(op_, "ln")) link(pa, pb);
			else if (!strcmp(op_, "mv")) rename(pa, pb);
			else if (!strcmp(op_, "rm")) unlink(pa);
			else if (!strcmp(op_, "mkdir")) mkdir(pa, 0755);
			else if (!strcmp(op_, "rmdir")) rmdir(pa);
			else if (!strcmp(op_, "chmod")) chmod(pa, 0600);
			else if (!strcmp(op_, "touch")) utimes(pa, NULL);
			else if (!strcmp(op_, "append")) { int fd = open(pa, O_WRONLY | O_APPEND); write(fd, "y", 1); close(fd); }
			(void)n;
		}
		usleep(500000); FSEventStreamFlushSync(st); sleep(atoi(argv[3]));
		FSEventStreamStop(st); FSEventStreamInvalidate(st); FSEventStreamRelease(st);
		printf("events %d\n", nev); return 0;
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
		if (getenv("FSPROBE_FEED") && getenv("FSPROBE_FEEDTOOL")) {	/* one fsfeed process does the whole sequence, so the events are milliseconds apart as on a Mac */
			char cmd[2400]; snprintf(cmd, sizeof cmd, "%s %s scen %s %s", getenv("FSPROBE_FEEDTOOL"), getenv("FSPROBE_FEED"), f, g); system(cmd);
		} else {
			op("create", f, 0);
			if (getenv("FSPROBE_GAP")) usleep((useconds_t)(atof(getenv("FSPROBE_GAP")) * 1e6));
			op("mv", f, g);
			if (getenv("FSPROBE_GAP")) usleep((useconds_t)(atof(getenv("FSPROBE_GAP")) * 1e6));
			op("rm", g, 0);
		}
		if (getenv("FSPROBE_SETTLE")) usleep((useconds_t)(atof(getenv("FSPROBE_SETTLE")) * 1e6));
		FSEventStreamFlushSync(st); printf("flushed after create\n");
		FSEventStreamFlushSync(st); printf("flushed after rename\n");
		FSEventStreamFlushSync(st); printf("flushed after unlink\n");
		sleep(secs);
		FSEventStreamStop(st); FSEventStreamInvalidate(st); FSEventStreamRelease(st);
		printf("events %d\n", nev);
		return 0;
	}
	return 2;
}
