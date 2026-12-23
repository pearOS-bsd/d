/* csd-capi: Apple's own CarbonCore client against OUR coreservicesd, in one process.  The server runs in a thread under a service name that is registered with the bootstrap port
 * for this pid (bootstrap_register2) and CORESERVICESD_SERVICE_NAME makes CarbonCore's checkinWithServer look that name up; the main thread then calls the CarbonCore API
 * (FSPathMakeRef, FSGetVolumeInfo, FSGetCatalogInfo) of the Mac's CoreServices, so what it prints is what Apple's code makes of our universe.  Run it without CSD_THREAD=1 against
 * the system's coreservicesd (the Mac's) and diff.  Plain C, no Apple header. */
typedef unsigned int u32;
typedef unsigned long u64;
typedef unsigned char u8;
typedef short i16;
extern u32 bootstrap_port;
extern int bootstrap_register2(u32 bp, const char *name, u32 port, u64 flags);
extern int mach_port_allocate(u32 task, u32 right, u32 *name);
extern int mach_port_insert_right(u32 task, u32 name, u32 poly, u32 type);
extern int pthread_create(u64 *t, const void *attr, void *(*fn)(void *), void *arg);
extern int usleep(u32 us);
extern int setenv(const char *n, const char *v, int o);
extern long write(int fd, const void *buf, unsigned long n);
extern u32 mach_task_self_;
extern int csd_serve(u32 port);
extern void csd_set_log(int on);
extern char *getenv(const char *);
extern int getpid(void);
extern int FSPathMakeRef(const u8 *path, void *ref, u8 *isDir);
extern int FSGetVolumeInfo(i16 volume, u64 index, i16 *actual, u32 which, void *info, void *name, void *root);
extern int FSGetCatalogInfo(const void *ref, u32 which, void *info, void *name, void *spec, void *parent);
static void out(const char *s) { unsigned long n = 0; while (s[n]) n++; write(1, s, n); }
static void hex(u64 v, int digits) { char b[20]; int i; for (i = 0; i < digits; i++) b[i] = "0123456789abcdef"[(v >> (4 * (digits - 1 - i))) & 15]; b[digits] = 0; out(b); }
static u32 svcport;
static void *srv(void *a) { csd_set_log(getenv("CSD_LOG") != 0); csd_serve(svcport); return (0); }
int main(int argc, char **argv)
{
	static u8 ref[80], root[80], info[1024], name[1024], cat[1024];
	u64 t;
	i16 actual;
	u8 isdir = 0;
	int kr, i;

	if (getenv("CSD_THREAD")) {
		mach_port_allocate(mach_task_self_, 1, &svcport);
		mach_port_insert_right(mach_task_self_, svcport, svcport, 20);
		{
			static char nm[64] = "com.pearos.cf4.capi.";
			int k = 20, pid = getpid(), d = 1000000;

			while (d > pid) d /= 10;
			for (; d; d /= 10) nm[k++] = (char)('0' + (pid / d) % 10);
			nm[k] = 0;
			kr = bootstrap_register2(bootstrap_port, nm, svcport, 0);
			out("register kr "); hex((u32)kr, 8); out("\n");
			setenv("CORESERVICESD_SERVICE_NAME", nm, 1);
		}
		pthread_create(&t, 0, srv, 0);
		usleep(1500000);
	}
	kr = FSPathMakeRef((const u8 *)"/", ref, &isdir);
	out("FSPathMakeRef / kr "); hex((u32)kr, 8); out(" isdir "); hex(isdir, 2); out(" ref"); for (i = 0; i < 16; i++) { out(" "); hex(ref[i], 2); } out("\n");
	for (i = 1; i <= 3; i++) {
		for (t = 0; t < sizeof info; t++) info[t] = name[t] = 0;
		actual = 0;
		kr = FSGetVolumeInfo(0, (u64)i, &actual, 0x7ffu, info, name, root);
		out("FSGetVolumeInfo index "); hex(i, 1); out(" kr "); hex((u32)kr, 8); out(" vref "); hex((u32)(unsigned short)actual, 4);
		out(" info"); for (t = 0; t < 0x60; t++) { if (t % 16 == 0) out(" |"); hex(info[t], 2); }
		out(" name "); for (t = 0; t < 16 && (name[2 + t * 2] || name[3 + t * 2]); t++) { char c[2]; c[0] = (char)name[2 + t * 2]; c[1] = 0; out(c); }
		out("\n");
	}
	for (t = 0; t < sizeof cat; t++) cat[t] = 0;
	kr = FSGetCatalogInfo(ref, 0x1fffu, cat, name, 0, 0);
	out("FSGetCatalogInfo / kr "); hex((u32)kr, 8); out(" info"); for (t = 0; t < 0x40; t++) { if (t % 16 == 0) out(" |"); hex(cat[t], 2); } out("\n");
	for (i = 1; i < argc; i++) {	/* real paths: the reference (without its last, varying bytes), then the catalog info of it (node flags, parent, node id) */
		static u8 r2[80], ci[256];
		u8 d2 = 0;

		for (t = 0; t < sizeof ci; t++) ci[t] = 0;
		kr = FSPathMakeRef((const u8 *)argv[i], r2, &d2);
		out("path "); out(argv[i]); out(": FSPathMakeRef kr "); hex((u32)kr, 8); out(" isdir "); hex(d2, 2); out(" ref"); for (t = 0; t < 12; t++) { out(" "); hex(r2[t], 2); }
		if (kr == 0) {
			kr = FSGetCatalogInfo(r2, 0x1cu, ci, 0, 0, 0);
			out(" | FSGetCatalogInfo kr "); hex((u32)kr, 8); out(" info"); for (t = 0; t < 0x20; t++) { out(" "); hex(ci[t], 2); }
		}
		out("\n");
	}
	return (0);
}
