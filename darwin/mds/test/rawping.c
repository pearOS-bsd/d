/* rawping: no XPC, no framework: bootstrap_look_up of a service, one raw MIG message (mdsPingServer, id 14000), reply with a timeout.  Exit 0 = answered, 1 = lookup failed, 2 = no answer in time.
 * Used to tell the lab's launchd / Mach IPC apart from XPC when a client gets no answer (docs/development/MDS.md). */
typedef unsigned int u32;
extern u32 bootstrap_port, mach_task_self_; extern int bootstrap_look_up(u32, const char *, u32 *); extern int mach_msg(void *, int, u32, u32, u32, u32, u32); extern int mach_port_allocate(u32, u32, u32 *);
extern int write(int, const void *, unsigned long); extern int printf(const char *, ...) __asm("_printf");
int main(int argc, char **argv) {
	u32 port = 0, reply = 0, m[16] = { 0 }; int kr, i, n = argc > 1 ? 1 : 1; const char *name = "com.apple.metadata.mds.legacy"; (void)n; (void)argv;
	for (i = 0; i < 1; i++) {
		kr = bootstrap_look_up(bootstrap_port, name, &port); if (kr) { printf("lookup failed 0x%x\n", kr); return 1; }
		mach_port_allocate(mach_task_self_, 1, &reply);
		m[0] = 0x1513 & 0xff | (0x15 << 8); m[0] = 0x00001513; m[1] = 24; m[2] = port; m[3] = reply; m[5] = 14000;
		kr = mach_msg(m, 1 | 2 | 0x100, 24, 64, reply, 3000, 0);	/* send + receive, timeout 3 s */
		if (kr) { printf("mach_msg failed 0x%x\n", kr); return 2; }
	}
	printf("answered id %u\n", m[5]); return 0;
}
