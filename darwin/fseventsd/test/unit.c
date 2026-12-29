/* unit: the parts of fseventsd.c that a client cannot reach on demand: the sl-compat record, the bounded client queue with UserDropped, the check of the history against the volume and what happens
 * when the daemon lets go of a volume.  No com.apple.FSEvents is taken, so it runs on a Mac (with the Mac's kernel calls) next to Apple's daemon.
 * cc -arch x86_64 -w -o unit unit.c -lz && ./unit DIR      (DIR: an empty directory on a volume, e.g. /private/tmp/fse-unit; MNT=/System/Volumes/Data names its volume) */
#define main fseventsd_main
#include "../fseventsd.c"
#undef main
extern int printf(const char *, ...);
extern unsigned int sleep(unsigned int);
extern int mach_port_insert_right(u32, u32, u32, u32);
extern int mach_port_set_attributes(u32, u32, int, u32 *, u32);
static int fails;
#define CHECK(c, what) do { if (c) printf("ok   %s\n", what); else { printf("FAIL %s\n", what); fails++; } } while (0)

static int nrec; static char recs[8][64];
static void count_cb(void *c, u64 id, u32 fl, u64 ino, u32 doc, const char *path) { if (nrec < 8) strlcpy(recs[nrec], path, 64); nrec++; }

/* one message of the callback routine from our own port: number of events and the flags of the first, -1 when there is none */
static int take_msg(u32 port, u32 *first) {
	static u32 buf[1024]; u64 a; u32 sz;
	if (mach_msg(buf, 2 | 0x100 /* RCV | RCV_TIMEOUT */, 0, sizeof buf, port, 0, 0)) return -1;
	memcpy(&a, buf + 11, 8); *first = *(u32 *)a; sz = buf[25];
	mach_msg_destroy(buf); return (int)sz;
}

int main(int argc, char **argv) {
	static vol_t v; char p[1300]; u8 st[144];
	const char *dir = argc > 1 ? argv[1] : "fse-unit", *mnt = getenv("MNT") ? getenv("MNT") : "/";
	crcinit(); mkdir(dir, 0700);

	/* 1. a record .fseventsd/sl-compat ends the page it is in; the next page is read again */
	{ static const char *names[2][3] = { { "a", ".fseventsd/sl-compat", "b" }, { "c", 0, 0 } }; int pg, i;
	  strlcpy(v.dir, dir, sizeof v.dir); strlcpy(v.mnt, mnt, sizeof v.mnt);
	  for (pg = 0; pg < 2; pg++) { for (i = 0; i < 3 && names[pg][i]; i++) { ent_t e; memset(&e, 0, sizeof e); e.id = 10 * pg + i + 1; e.path = (char *)names[pg][i]; page_add(&v, &e); } page_flush(&v); }
	  each_record(v.curfile, count_cb, 0);
	  CHECK(nrec == 2 && !strcmp(recs[0], "a") && !strcmp(recs[1], "c"), "sl-compat ends its page");
	  unlink(v.curfile); v.curfile[0] = 0; }

	/* the pages of older releases: 1SLD and 2SLD, big-endian, the checksum without the shift */
	{ static const struct { const char *magic; int big, ver, old; } f[] = { { "1SLD", 0, 1, 1 }, { "2SLD", 0, 2, 0 }, { "DLS3", 1, 3, 0 }, { "DLS1", 1, 1, 1 } };
	  u8 raw[4096], *q = raw, *gz; u64 gl; int i, k, fd;
	  for (i = 0; i < 4; i++) { u8 pg[64] = {0}; u32 len = 12 + 2 + (f[i].ver == 1 ? 12 : f[i].ver == 2 ? 20 : 24), c;
		memcpy(pg, f[i].magic, 4); for (k = 0; k < 4; k++) pg[8 + k] = len >> (8 * (f[i].big ? 3 - k : k));
		pg[12] = 'a' + i; pg[14 + (f[i].big ? 7 : 0)] = 40 + i;	/* path, event id */
		c = f[i].old ? pagecrc_old(pg, len) : pagecrc(pg, len); for (k = 0; k < 4; k++) pg[4 + k] = c >> (8 * (f[i].big ? 3 - k : k));
		memcpy(q, pg, len); q += len; }
	  gz = gzip_page(raw, q - raw, &gl); snprintf(p, sizeof p, "%s.old", dir); fd = open(p, 0x601, 0600); write(fd, gz, gl); close(fd); free(gz);
	  nrec = 0; each_record(p, count_cb, 0); unlink(p);
	  CHECK(nrec == 4 && !strcmp(recs[0], "a") && !strcmp(recs[1], "b") && !strcmp(recs[2], "c") && !strcmp(recs[3], "d"), "1SLD, 2SLD and big-endian pages are read"); }

	/* 2. a client that does not read: 32 events a message, 456 wait, the rest is dropped and announced once */
	{ static stream_t s; u32 port = 0, first = 0; int i, n, msgs = 0, events = 0, max = 0;
	  mach_port_allocate(mach_task_self_, 1, &port); mach_port_insert_right(mach_task_self_, port, port, 20 /* MAKE_SEND */);
	  { u32 limit = 5; mach_port_set_attributes(mach_task_self_, port, 1 /* MACH_PORT_LIMITS_INFO */, &limit, 1); }	/* a Mac's default; darwinator's is larger */
	  s.used = 1; s.d2f = port; s.historydone_sent = 1; s.np = 1; s.paths[0] = "/w";
	  for (i = 1; i <= 200000 && !s.dropped; i++) {	/* until the port and then the queue are full */ snprintf(p, sizeof p, "/w/f%d", i); stream_queue(&s, i, W_CREATED | W_FILE, p, i, 0, 0); }
	  CHECK(s.dropped && s.live == QUEUE_SLOTS - 1, "queue of a stalled client is full at 456 events");
	  CHECK(s.queued_id < s.dropped_id, "a flush does not wait for a dropped event");
	  u64 lost = s.dropped_id;
	  s.blocked_ms = now_ms() - SEND_GIVE_UP_MS - 1; stream_flush(&s);	/* 10 s later: the message that waited is given up */
	  CHECK(s.live < QUEUE_SLOTS - 1, "after 10 s the waiting events are given up");
	  while ((n = take_msg(port, &first)) >= 0) { msgs++; events += n; if (n > max) max = n; }
	  CHECK(msgs > 0 && max == EVENT_CHUNK, "messages carry at most 32 events");
	  s.blocked_ms = 0; stream_flush(&s);
	  n = take_msg(port, &first);
	  CHECK(n == 1 && first == W_USERDROP && lost, "the next message is one UserDropped event");
	  for (i = 0; i < 100; i++) { while (take_msg(port, &first) >= 0) ; if (!s.npend) break; s.blocked_ms = 0; stream_flush(&s); }
	  CHECK(!s.npend && !s.dropped && !s.live, "the rest follows"); }

	/* 3. the history against the volume (check_vol_last_mod_time) and letting go of the volume */
	{ char old[37]; u32 t = 0, w = 0; int have;
	  memset(&v, 0, sizeof v); strlcpy(v.dir, dir, sizeof v.dir); strlcpy(v.mnt, mnt, sizeof v.mnt);
	  uuid_write(&v); strlcpy(old, v.uuid, 37);
	  have = !fsctl(dir, HFSIOC_GET_MOUNT_TIME, &t, 0) && !fsctl(dir, HFSIOC_GET_LAST_MTIME, &w, 0);
	  printf("     mount time / last mtime requests: %s (mounted %u, written %u, now %ld)\n", have ? "answered" : "not supported", t, w, time(NULL));
	  check_vol_last_mod_time(&v);
	  if (!have) CHECK(v.nomtime && strcmp(old, v.uuid), "no mount time: the logs cannot be trusted");
	  else {
		CHECK(!v.nomtime && !strcmp(old, v.uuid), "touched just now: history kept");
		sleep(7); check_vol_last_mod_time(&v);
		if (time(NULL) - (long)t >= 120) CHECK(strcmp(old, v.uuid), "daemon away for a while on a volume mounted long ago: history destroyed, new UUID");
		else CHECK(!strcmp(old, v.uuid), "freshly mounted volume: history kept");
		strlcpy(old, v.uuid, 37); sleep(7); vol_close(&v); check_vol_last_mod_time(&v);
		CHECK(!strcmp(old, v.uuid), "letting go touches fseventsd-uuid: history kept");
	  }
	  v.nomtime = 1; v.ignored = 0; vol_close(&v);
	  CHECK(lstat_(dir, st) != 0, "without mount time the history goes when the daemon lets go"); }
	/* 4. log files out of order, and the log directory of a root volume that cannot be written */
	{ char d[1024], f[1200]; int fd;
	  snprintf(d, sizeof d, "%s.order", dir); mkdir(d, 0700);
	  snprintf(f, sizeof f, "%s/%016lx", d, 0x100000000UL); fd = open(f, 0x601, 0600); write(fd, "x", 1); close(fd);
	  CHECK(logs_in_order(d), "one log file is in order");
	  sleep(2); snprintf(f, sizeof f, "%s/%016lx", d, 1UL); fd = open(f, 0x601, 0600); write(fd, "x", 1); close(fd);
	  CHECK(!logs_in_order(d), "a lower id written later, ids 2^31 apart: out of order");
	  unlink_logs(d); rmdir(d);
	  memset(&v, 0, sizeof v); strlcpy(v.dir, "/nonexistent/.fseventsd", sizeof v.dir);
	  CHECK(make_log_dir(&v, 0) != 0, "another volume that cannot be written is ignored");
	  fallback_dir = d; strlcpy(v.dir, "/nonexistent/.fseventsd", sizeof v.dir);
	  CHECK(!make_log_dir(&v, 1) && !strcmp(v.dir, d) && !lstat_(d, st), "a root that cannot be written logs to the fallback directory");
	  rmdir(d); }
	printf("%d failure(s)\n", fails);
	return fails != 0;
}
