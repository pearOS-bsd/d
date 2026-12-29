/* csd-selftest [UID [many]]: our coreservicesd and the csd-univ client in ONE process (a thread serves, the main thread connects the way CarbonCore does), so the universe can be
 * tested without a launchd of its own (the lab VM has one bootstrap port, held by whoever started first).  The client is csd-univ.c, the server is coreservicesd.c, both
 * built with -DCSD_LIB.  Prints the same text as csd-univ. */
typedef unsigned int u32;
typedef unsigned long u64;
extern int mach_port_allocate(u32 task, u32 right, u32 *name);
extern int mach_port_insert_right(u32 task, u32 name, u32 poly, u32 type);
extern int pthread_create(u64 *t, const void *attr, void *(*fn)(void *), void *arg);
extern int usleep(u32 us);
extern u32 mach_task_self_;
extern int csd_serve(u32 port);
extern void csd_set_log(int on);
extern int csd_univ_run(u32 service, u32 uid);
extern int csd_univ_many;
static u32 svcport;
static void *srv(void *a) { csd_set_log(!csd_univ_many); csd_serve(svcport); return (0); }
int main(int argc, char **argv)
{
	u64 t;
	u32 uid = 0, i;

	if (argc > 1) for (i = 0; argv[1][i]; i++) uid = uid * 10 + (argv[1][i] - '0');
	mach_port_allocate(mach_task_self_, 1, &svcport);
	mach_port_insert_right(mach_task_self_, svcport, svcport, 20);
	csd_univ_many = argc > 2 && argv[2][0] == 'm';
	pthread_create(&t, 0, srv, 0);
	usleep(1500000);
	return (csd_univ_run(svcport, uid));
}
