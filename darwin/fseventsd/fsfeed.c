/* fsfeed: TEST STAND-IN for the kernel side of /dev/fsevents until darwinator emits real events.  It performs a real file system operation and appends the record the kernel
 * would have produced for it (xnu bsd/vfs/vfs_fsevents.c copy_out_kfse layout, with the real dev / ino / mode / uid of the object) to the feed fseventsd reads (FSEVENTSD_FEED).
 * Usage: fsfeed FEED create|write|mkdir|rm|rmdir|chmod|touchx PATH | fsfeed FEED mv FROM TO | fsfeed FEED raw TYPE PATH   (TYPE = FSE_* number, no operation)
 * BSD-2-Clause, plain C like the daemons; NOT part of the image. */
typedef unsigned int u32; typedef unsigned long u64; typedef unsigned short u16; typedef int i32;
extern int open(const char *, int, ...); extern long write(int, const void *, unsigned long); extern int close(int); extern int mkdir(const char *, int); extern int rmdir(const char *);
extern int unlink(const char *); extern int rename(const char *, const char *); extern int chmod(const char *, int); extern int getpid(void); extern unsigned long strlen(const char *);
extern void *memcpy(void *, const void *, unsigned long); extern int stat_(const char *, void *) __asm("_stat$INODE64"); extern int gettimeofday(void *, void *); extern int strcmp(const char *, const char *);
extern unsigned long strtoul(const char *, char **, int);
static unsigned char rec[8192]; static int rl;
static void a(u16 t, const void *d, u16 l) { memcpy(rec + rl, &t, 2); memcpy(rec + rl + 2, &l, 2); memcpy(rec + rl + 4, d, l); rl += 4 + l; }
static void hdr(i32 type) { i32 p = getpid(); rl = 0; memcpy(rec, &type, 4); memcpy(rec + 4, &p, 4); rl = 8; }
static void obj(const char *path, int have) {	/* the argument group of one object: path, dev, ino, mode, uid, gid */
	unsigned char st[144]; u32 dev = 0, uid = 0, gid = 0; u64 ino = 0; i32 mode = 0; unsigned short m;
	a(2, path, strlen(path) + 1);
	if (have && !stat_(path, st)) { memcpy(&dev, st, 4); memcpy(&m, st + 4, 2); mode = m; memcpy(&ino, st + 8, 8); memcpy(&uid, st + 16, 4); memcpy(&gid, st + 20, 4); gid = 0; a(9, &dev, 4); a(7, &ino, 8); a(10, &mode, 4); a(8, &uid, 4); a(11, &gid, 4); }
}
static void fin(int fd) { u64 t[2], ab; gettimeofday(t, 0); ab = t[0] * 1000000000UL + t[1] * 1000; a(5, &ab, 8); u16 d = 0xb33f; memcpy(rec + rl, &d, 2); rl += 2; write(fd, rec, rl); }
int main(int argc, char **argv) {
	int fd, t; const char *op, *p, *q = 0; unsigned char one = 'x';
	if (argc < 4) return 2;
	fd = open(argv[1], 1 | 8, 0); if (fd < 0) return 3;	/* O_WRONLY|O_APPEND */
	op = argv[2]; p = argv[3]; if (argc > 4) q = argv[4];
	if (!strcmp(op, "create")) { int f = open(p, 0x201 | 0x200, 0644); if (f < 0) return 4; close(f); hdr(0); obj(p, 1); fin(fd); }
	else if (!strcmp(op, "write")) { int f = open(p, 0x201 | 0x8, 0644); if (f < 0) return 4; write(f, &one, 1); close(f); hdr(4); obj(p, 1); fin(fd); }
	else if (!strcmp(op, "mkdir")) { if (mkdir(p, 0755)) return 4; hdr(7); obj(p, 1); fin(fd); }
	else if (!strcmp(op, "rm")) { hdr(1); obj(p, 1); if (unlink(p)) return 4; fin(fd); }
	else if (!strcmp(op, "rmdir")) { hdr(1); obj(p, 1); if (rmdir(p)) return 4; fin(fd); }
	else if (!strcmp(op, "chmod")) { if (chmod(p, 0600)) return 4; hdr(2); obj(p, 1); fin(fd); }
	else if (!strcmp(op, "mv") && q) { hdr(3); obj(p, 1); if (rename(p, q)) return 4; obj(q, 1); fin(fd); }
	else if (!strcmp(op, "scen") && q) { int f2 = open(p, 0x201 | 0x200, 0644); if (f2 < 0) return 4; write(f2, &one, 1); close(f2); hdr(0); obj(p, 1); fin(fd); hdr(4); obj(p, 1); fin(fd); hdr(3); obj(p, 1); if (rename(p, q)) return 4; obj(q, 1); fin(fd); hdr(1); obj(q, 1); if (unlink(q)) return 4; fin(fd); }
	else if (!strcmp(op, "raw") && q) { t = (int)strtoul(p, 0, 0); hdr(t); obj(q, 0); fin(fd); }
	else return 2;
	return 0;
}
