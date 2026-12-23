/* csd-probe SERVICE: the requests of CarbonCore's client of coreservicesd (MIG 10050 check-in, 10010, 10019 x2, 10053, 10052, 10054, an unknown id), printed as
 * normalized reply words (port names -> P, pids/uids as sent).  Run against Apple's coreservicesd and ours and diff the output. */
typedef unsigned int u32;
typedef unsigned long u64;
extern u32 bootstrap_port;
extern int bootstrap_look_up(u32 bp, const char *name, u32 *port);
extern int mach_msg(void *msg, int opt, u32 ssz, u32 rsz, u32 rname, u32 to, u32 notify);
extern long write(int fd, const void *buf, unsigned long n);
extern int mach_port_allocate(u32 task, u32 right, u32 *name);
extern u32 mach_task_self_;
static void out(const char *s) { unsigned long n = 0; while (s[n]) n++; write(1, s, n); }
static void hex(u64 v, int digits) { char b[20]; int i; for (i = 0; i < digits; i++) b[i] = "0123456789abcdef"[(v >> (4 * (digits - 1 - i))) & 15]; b[digits] = 0; out(b); }

static u32 rp, cplx;	/* 0x80000000: the next request is a complex message */

int
main(int argc, char **argv)
{
	static u32 m[1024];
	u32 svc = 0, sess = 0, i;
	int kr;

	kr = bootstrap_look_up(bootstrap_port, argc > 1 ? argv[1] : "com.apple.CoreServices.coreservicesd", &svc);
	if (kr) { out("look-up failed\n"); return (1); }
	mach_port_allocate(mach_task_self_, 1, &rp);
#define SEND(what, dest, size, id, setup, nwords) do { \
	for (i = 0; i < 1024; i++) m[i] = 0; m[5] = (id); setup; \
	m[0] = 0x1513 | cplx; m[1] = (size); m[2] = (dest); m[3] = rp; \
	kr = mach_msg(m, 1 | 2 | 0x40, (size), sizeof(m), rp, 5000, 0); \
	out(what); out(" kr "); hex((u32)kr, 8); \
	if (kr == 0) { /* words with port names masked */ u32 k; out(" id "); hex(m[5], 8); out(" size "); hex(m[1], 8); out(" bits "); hex(m[0] & ~0xffu, 8); for (k = 6; k < 6 + (nwords); k++) { out(" "); hex(m[k], 8); } } out("\n"); } while (0)
	SEND("checkin", svc, 0x18, 10050, , 0);
	if (kr == 0 && (m[0] & 0x80000000)) { sess = m[7]; out("  descriptor count "); hex(m[6], 8); out(" disp+type "); hex(m[9], 8); out(" NDR "); hex(m[10], 8); out(" "); hex(m[11], 8); out(" ret "); hex(m[12], 8); out(" flag "); hex(m[13] & 0xff, 8); out("\n"); }
	if (!sess) sess = svc;
	SEND("getsessionuid", sess, 0x24, 10010, m[8] = 0, 4);
	SEND("findservice FileIDTreeStorage", sess, 300, 10019, { char *n = (char *)(m + 9); const char *s = "FileIDTreeStorage"; int k; for (k = 0; s[k]; k++) n[k] = s[k]; }, 4);
	SEND("findservice bogus", sess, 300, 10019, { char *n = (char *)(m + 9); n[0] = 'x'; }, 4);
	SEND("disconnect", sess, 0x24, 10053, , 3); out("  (the flag byte is the low byte of the word above; the bytes above it are not written by Apple)\n");
	SEND("createcacheable bogus factory", sess, 0x128, 10011, { m[9] = 9; ((char *)(m + 10))[0] = 'x'; }, 4);
	SEND("flushcache handle 0", sess, 0x28, 10012, , 4);
	SEND("getdata handle 0", sess, 0x2c, 10013, m[10] = 1, 9);
	SEND("getdata string key handle 0", sess, 0x128, 10014, ((char *)(m + 10))[0] = 'x', 9);
	cplx = 0x80000000u;
	SEND("control handle 0", sess, 0x44, 10016, { m[6] = 1; m[9] = 0x01000100; }, 9);
	SEND("control string key handle 0", sess, 0x140, 10017, { m[6] = 1; m[9] = 0x01000100; }, 9);
	SEND("control domains handle 0", sess, 0x6c, 10018, { m[6] = 3; m[9] = m[13] = m[17] = 0x01000100; }, 19);
	cplx = 0;
	SEND("unknown id 9999", sess, 0x18, 9999, , 4);
	/* last: Apple's daemon of 26.7.2 exits on this one here (the reply of its not-found path) */
	SEND("getdata domains handle 0", sess, 0x2c, 10015, , 19);
	return (0);
}
