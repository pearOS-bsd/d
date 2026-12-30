/* runningboardd of pearOS: the service com.apple.runningboard (the job of the Mac's /System/Library/LaunchDaemons/com.apple.runningboardd.plist), wire-compatible
 * with the Mac's runningboardd for what the clients of pearOS ask (RunningBoardServices: XPC dictionaries {rbs_selector, rbs_argument_N}, objects in the
 * BSXPC coding {bsx_class, ivars}; research/docs/RUNNINGBOARD-WIRE.md):
 *  - handshakeWithRequest: the RBSHandshakeResponse with the RBSProcessHandle of the caller.  Its identity is what the Mac's daemon gives (captured on
 *    the Mac VM): RBSOSServiceProcessIdentity {_jobLabel, _type 2, _auid, _pid 0} for a process that launchd started as a job (FrontBoard then allows
 *    the reconnection of scenes: -[RBSProcessHandle hasConsistentLaunchdJob]), RBSOpaqueProcessIdentity {"anon<name>(uid)"} for any other one.  The
 *    audit token is the caller's, as a keyed archive of BSAuditToken.  The job of a pid comes from launchd's pid files (/var/run/pearos-jobs/<label>.pid).
 *  - every other selector of RBSServiceLocalProtocol, with the Mac's entitlement checks and errors: handles and states by predicate, process state
 *    monitors, death subscriptions, assertions (their list, their end with the target), terminate requests, exit contexts, task name ports, state
 *    capture; executeLaunchRequest:error: for an existing process and for a new application, which it starts (launch_request).
 *  - anything else: the error reply of the Mac (RBSServiceErrorDomain 501, "The server has no implementation for this message").
 * Not done: an assertion changes nothing in the scheduler (no jetsam band, CPU role, App Nap or suspension), and the rules of the assertion domains
 * (/System/Library/RunningBoard) are not read.  See README.md.
 * Our own code (BSD-2-Clause).  Freestanding: libSystem of the Mac at run time. */
typedef void *xpc_object_t;
typedef void *dq;
extern void dispatch_async(dq q, void (^b)(void));
extern xpc_object_t xpc_connection_create_mach_service(const char *name, dq q, unsigned long flags);
extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern void xpc_connection_resume(xpc_object_t c);
extern void xpc_connection_cancel(xpc_object_t c);
extern void xpc_release(xpc_object_t o);
extern xpc_object_t xpc_retain(xpc_object_t o);
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_connection_send_message(xpc_object_t c, xpc_object_t m);
extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t m);
extern void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long v);
extern void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long v);
extern void xpc_dictionary_set_value(xpc_object_t d, const char *k, xpc_object_t v);
extern xpc_object_t xpc_dictionary_create(const char *const *keys, const xpc_object_t *values, unsigned long count);
extern const char *xpc_dictionary_get_string(xpc_object_t d, const char *k);
extern xpc_object_t xpc_dictionary_get_value(xpc_object_t d, const char *k);
extern xpc_object_t xpc_data_create(const void *b, unsigned long n);
extern xpc_object_t xpc_bool_create(int v);
extern xpc_object_t xpc_array_create(const xpc_object_t *objects, unsigned long count);
extern unsigned long xpc_array_get_count(xpc_object_t a);
extern xpc_object_t xpc_array_get_value(xpc_object_t a, unsigned long i);
extern int getpid(void);
extern int xpc_connection_get_pid(xpc_object_t c);
extern unsigned int xpc_connection_get_euid(xpc_object_t c);
extern void xpc_connection_get_audit_token(xpc_object_t c, void *token);
extern void *xpc_get_type(xpc_object_t o);
extern const struct _xpc_type_s _xpc_type_connection, _xpc_type_dictionary, _xpc_type_array;
extern dq dispatch_queue_create(const char *label, void *attr);
extern void dispatch_main(void);
extern long write(int fd, const void *buf, unsigned long n);
extern long read(int fd, void *buf, unsigned long n);
extern int open(const char *path, int flags, ...);
extern int close(int fd);
extern void *opendir(const char *name) __asm("_opendir$INODE64");
extern struct rb_dirent { unsigned long long d_ino, d_seekoff; unsigned short d_reclen, d_namlen; unsigned char d_type; char d_name[1024]; } *readdir(void *dir) __asm("_readdir$INODE64");
extern int closedir(void *dir);
extern int proc_pidpath(int pid, void *buf, unsigned int size);
extern int proc_pidinfo(int pid, int flavor, unsigned long long arg, void *buf, int size);
extern long xpc_dictionary_get_int64(xpc_object_t d, const char *k);
extern unsigned long time(void *t);
extern char *xpc_copy_description(xpc_object_t o);
extern void free(void *p);

extern int fork(void);
extern char *getenv(const char *name);
extern void *calloc(unsigned long n, unsigned long size);
extern int execve(const char *path, char *const argv[], char *const envp[]);
extern void _exit(int status) __attribute__((noreturn));
extern int setuid(unsigned int uid);
extern int setgid(unsigned int gid);
extern int setsid(void);
extern int dup2(int from, int to);
extern int chdir(const char *path);
extern int getgrouplist(const char *name, int basegid, int *groups, int *ngroups);
extern int setgroups(int ngroups, const unsigned int *gidset);
extern struct rb_passwd { char *pw_name, *pw_passwd; unsigned int pw_uid, pw_gid; long pw_change; char *pw_class, *pw_gecos, *pw_dir, *pw_shell; long pw_expire; } *getpwuid(unsigned int uid);
extern void (*signal(int sig, void (*fn)(int)))(int);
extern void *malloc(unsigned long n);
extern const char *xpc_string_get_string_ptr(xpc_object_t o);
extern int xpc_dictionary_apply(xpc_object_t d, int (^applier)(const char *key, xpc_object_t value));

extern void xpc_array_append_value(xpc_object_t a, xpc_object_t v);
extern xpc_object_t xpc_string_create(const char *s);
extern void xpc_connection_set_target_queue(xpc_object_t c, dq q);
extern xpc_object_t xpc_connection_copy_entitlement_value(xpc_object_t c, const char *name);
extern _Bool xpc_bool_get_value(xpc_object_t b);
extern xpc_object_t xpc_create_from_plist(const void *data, unsigned long len);
extern unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern long xpc_int64_get_value(xpc_object_t o);
extern xpc_object_t xpc_copy(xpc_object_t o);
extern xpc_object_t xpc_date_create(long ns);
extern void xpc_dictionary_set_double(xpc_object_t d, const char *k, double v);
extern xpc_object_t xpc_mach_send_create(unsigned int port);
extern int task_name_for_pid(unsigned int task, int pid, unsigned int *port);
extern unsigned int mach_task_self_;
extern const struct _xpc_type_s _xpc_type_array, _xpc_type_int64, _xpc_type_bool;
extern int proc_listallpids(void *buf, int size);
extern int csops(int pid, unsigned int ops, void *addr, unsigned long size);
extern int kill(int pid, int sig);
extern int getpid(void);
extern void *dispatch_source_create(const void *type, unsigned long handle, unsigned long mask, dq q);
extern void dispatch_source_set_event_handler(void *s, void (^h)(void));
extern void dispatch_source_cancel(void *s);
extern void dispatch_resume(void *s);
extern void dispatch_release(void *s);
extern const char _dispatch_source_type_proc;
extern unsigned long dispatch_time(unsigned long when, long delta);
extern void dispatch_after(unsigned long when, dq q, void (^b)(void));

static void out(const char *s) { unsigned long n = 0; while (s[n]) n++; write(2, s, n); }
static int streq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static unsigned long slen(const char *s) { unsigned long n = 0; while (s[n]) n++; return n; }

static const unsigned char rbs_archive[278] = {0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd4,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x0a,0x58,0x24,0x76,0x65,0x72,0x73,0x69,0x6f,0x6e,0x59,0x24,0x61,0x72,0x63,0x68,0x69,0x76,0x65,0x72,0x54,0x24,0x74,0x6f,0x70,0x58,0x24,0x6f,0x62,0x6a,0x65,0x63,0x74,0x73,0x12,0x00,0x01,0x86,0xa0,0x5f,0x10,0x0f,0x4e,0x53,0x4b,0x65,0x79,0x65,0x64,0x41,0x72,0x63,0x68,0x69,0x76,0x65,0x72,0xd1,0x08,0x09,0x55,0x33,0x35,0x37,0x37,0x30,0x80,0x01,0xa4,0x0b,0x0c,0x11,0x12,0x55,0x24,0x6e,0x75,0x6c,0x6c,0xd2,0x0d,0x0e,0x0f,0x10,0x56,0x24,0x63,0x6c,0x61,0x73,0x73,0x5b,0x5f,0x61,0x75,0x64,0x69,0x74,0x54,0x6f,0x6b,0x65,0x6e,0x80,0x03,0x80,0x02,0x4f,0x10,0x20,0xf5,0x01,0x00,0x00,0xf5,0x01,0x00,0x00,0x14,0x00,0x00,0x00,0xf5,0x01,0x00,0x00,0x14,0x00,0x00,0x00,0x2e,0x4e,0x00,0x00,0xc0,0x87,0x01,0x00,0x61,0xcb,0x00,0x00,0xd2,0x13,0x14,0x15,0x16,0x5a,0x24,0x63,0x6c,0x61,0x73,0x73,0x6e,0x61,0x6d,0x65,0x58,0x24,0x63,0x6c,0x61,0x73,0x73,0x65,0x73,0x5c,0x42,0x53,0x41,0x75,0x64,0x69,0x74,0x54,0x6f,0x6b,0x65,0x6e,0xa2,0x17,0x18,0x5c,0x42,0x53,0x41,0x75,0x64,0x69,0x74,0x54,0x6f,0x6b,0x65,0x6e,0x58,0x4e,0x53,0x4f,0x62,0x6a,0x65,0x63,0x74,0x08,0x11,0x1a,0x24,0x29,0x32,0x37,0x49,0x4c,0x52,0x54,0x59,0x5f,0x64,0x6b,0x77,0x79,0x7b,0x9e,0xa3,0xae,0xb7,0xc4,0xc7,0xd4,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x19,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xdd};
/* the label of the launchd job whose process is pid (launchd writes /var/run/pearos-jobs/<label>.pid; daemon(8) -p writes it for the jobs of a user) */
static int
job_of(int pid, char *label, unsigned long max)
{
	void *d = opendir("/var/run/pearos-jobs");
	struct rb_dirent *e;
	int found = 0;

	if (!d) return 0;
	while (!found && (e = readdir(d)) != 0) {
		char path[1100], buf[32];
		unsigned long n = e->d_namlen, i, k = 0;
		int fd, v = 0;
		long r;

		if (n < 5 || !streq(e->d_name + n - 4, ".pid")) continue;
		for (i = 0; "/var/run/pearos-jobs/"[i]; i++) path[k++] = "/var/run/pearos-jobs/"[i];
		for (i = 0; i < n && k < 1090; i++) path[k++] = e->d_name[i];
		path[k] = 0;
		if ((fd = open(path, 0)) < 0) continue;
		r = read(fd, buf, sizeof buf - 1); close(fd);
		if (r <= 0) continue;
		for (i = 0; i < (unsigned long)r && buf[i] >= '0' && buf[i] <= '9'; i++) v = v * 10 + (buf[i] - '0');
		if (v == pid && n - 4 < max) { for (i = 0; i < n - 4; i++) label[i] = e->d_name[i]; label[i] = 0; found = 1; }
	}
	closedir(d);
	return found;
}

/* the .app (or .xpc, .appex) bundle of an executable <dir>/Contents/MacOS/<name>: _path and _identifier of RBSProcessBundle, as the Mac's daemon sends them */
static int
bundle_of(const char *exe, char *dir, unsigned long max, char *ident, unsigned long imax)
{
	static unsigned char buf[262144];
	char plist[1100];
	unsigned long i, at = 0, k;
	xpc_object_t p;
	const char *v;
	long n;
	int fd;

	for (i = 0; exe[i]; i++)
		if (exe[i] == '/' && !__builtin_strncmp(exe + i, "/Contents/MacOS/", 16)) at = i;
	if (!at || at >= max || at + 32 >= sizeof plist) return 0;
	for (k = 0; k < at; k++) dir[k] = plist[k] = exe[k];
	dir[at] = 0;
	for (i = 0; "/Contents/Info.plist"[i]; i++) plist[k++] = "/Contents/Info.plist"[i];
	plist[k] = 0;
	ident[0] = 0;
	if ((fd = open(plist, 0)) < 0) return 0;
	n = read(fd, buf, sizeof buf); close(fd);
	if (n <= 0 || !(p = xpc_create_from_plist(buf, (unsigned long)n))) return 0;
	if (xpc_get_type(p) == (void *)&_xpc_type_dictionary && (v = xpc_dictionary_get_string(p, "CFBundleIdentifier")) != 0) {
		for (i = 0; v[i] && i + 1 < imax; i++) ident[i] = v[i];
		ident[i] = 0;
	}
	xpc_release(p);
	return 1;
}

static void
add_bundle(xpc_object_t bu, const char *exe)
{
	char dir[1024], ident[256];

	if (!bundle_of(exe, dir, sizeof dir, ident, sizeof ident)) return;
	xpc_dictionary_set_string(bu, "_path", dir);
	if (ident[0]) xpc_dictionary_set_string(bu, "_identifier", ident);
}

/* the key of a process' handle (_data): bit 62, the pid, the start time; kept so that a dead process still has its key */
static struct { int pid; unsigned long key; xpc_object_t handle; } keys[1024];	/* the handle made last: a dead process is still asked for */
static int alive(int pid);

static unsigned long
handle_key(int pid)
{
	unsigned int bi[34];
	int i = pid & 1023;

	if ((keys[i].pid != pid || alive(pid)) && proc_pidinfo(pid, 3, 0, bi, sizeof bi) >= 136) { keys[i].pid = pid; keys[i].key = (1UL << 62) | ((unsigned long)pid << 32) | bi[30]; }
	else if (keys[i].pid != pid) return (1UL << 62) | ((unsigned long)pid << 32);
	return keys[i].key;
}

/* the RBSProcessHandle of pid (BSXPC coding, as the Mac's daemon sends it in a handshake): tok is its audit token */
static xpc_object_t
make_handle(int pid, unsigned int uid, const unsigned int *tok)
{
	char label[256], path[1024], desc[300];
	xpc_object_t h = xpc_dictionary_create(0, 0, 0), ch = xpc_dictionary_create(0, 0, 0), id = xpc_dictionary_create(0, 0, 0);
	xpc_object_t at = xpc_dictionary_create(0, 0, 0), bu = xpc_dictionary_create(0, 0, 0);
	unsigned char ar[278];
	unsigned long q, k;

	path[0] = 0;
	if (proc_pidpath(pid, path, sizeof path) <= 0) path[0] = 0;
	if (job_of(pid, label, sizeof label)) {
		xpc_dictionary_set_int64(id, "_pid", 0);
		xpc_dictionary_set_string(id, "bsx_class", "RBSOSServiceProcessIdentity");
		xpc_dictionary_set_int64(id, "_type", 2);
		xpc_dictionary_set_string(id, "_jobLabel", label);
		xpc_dictionary_set_int64(id, "_auid", uid);
		out("runningboardd: handshake of a job: "); out(label); out("\n");
	} else {
		const char *base = path;
		char num[16]; int nn = 0; unsigned int u = uid;

		for (q = 0; path[q]; q++) if (path[q] == '/') base = path + q + 1;
		k = 0;
		for (q = 0; "anon<"[q]; q++) desc[k++] = "anon<"[q];
		for (q = 0; base[q] && k < 250; q++) desc[k++] = base[q];
		desc[k++] = '>'; desc[k++] = '(';
		do { num[nn++] = (char)('0' + u % 10); u /= 10; } while (u && nn < 15);
		while (nn) desc[k++] = num[--nn];
		desc[k++] = ')'; desc[k] = 0;
		xpc_dictionary_set_int64(id, "_pid", pid);
		xpc_dictionary_set_string(id, "bsx_class", "RBSOpaqueProcessIdentity");
		xpc_dictionary_set_int64(id, "_auid", uid);
		xpc_dictionary_set_string(id, "_description", desc);
	}
	xpc_dictionary_set_value(ch, "_identity", id);
	xpc_dictionary_set_uint64(ch, "_pid", (unsigned long)pid);
	for (q = 0; q < 278; q++) ar[q] = rbs_archive[q];
	for (q = 0; q < 32; q++) ar[126 + q] = ((unsigned char *)tok)[q];
	xpc_dictionary_set_value(ch, "bsx_archive", xpc_data_create(ar, 278));
	xpc_dictionary_set_string(at, "bsx_index", "35770");			/* the key of the token in the archive */
	xpc_dictionary_set_value(ch, "_bsAuditToken", at);
	/* bit 62: -[RBSProcessHandle initWithRBSXPCCoder:] makes the instance only with it (else the handle is "inert"); the pid in bits 32..61 serves lookupHandleForKey: */
	xpc_dictionary_set_uint64(ch, "_data", handle_key(pid));
	xpc_dictionary_set_string(bu, "bsx_class", "RBSProcessBundle");
	add_bundle(bu, path);
	if (xpc_dictionary_get_value(bu, "_path")) { xpc_dictionary_set_string(bu, "_executablePath", path); xpc_dictionary_set_string(ch, "_executablePath", path); }	/* as the Mac: paths only for a bundle */
	xpc_dictionary_set_value(ch, "_bundle", bu);
	xpc_dictionary_set_value(h, "_codedHandle", ch);
	xpc_dictionary_set_string(h, "bsx_class", "RBSProcessHandle");
	return h;
}

static void
handshake(xpc_object_t peer, xpc_object_t r)
{
	unsigned int tok[8], q;
	xpc_object_t rv = xpc_dictionary_create(0, 0, 0);

	for (q = 0; q < 8; q++) tok[q] = 0;
	xpc_connection_get_audit_token(peer, tok);
	xpc_dictionary_set_string(rv, "bsx_class", "RBSHandshakeResponse");
	xpc_dictionary_set_value(rv, "success-keys", xpc_array_create(0, 0));
	xpc_dictionary_set_value(rv, "success-values", xpc_array_create(0, 0));
	xpc_dictionary_set_value(rv, "fail-keys", xpc_array_create(0, 0));
	xpc_dictionary_set_value(rv, "fail-values", xpc_array_create(0, 0));
	xpc_dictionary_set_value(rv, "_handle", make_handle(xpc_connection_get_pid(peer), xpc_connection_get_euid(peer), tok));
	xpc_dictionary_set_value(r, "return-value", rv);
}

/* the RBSProcessHandle of pid for another client: its audit token is built the way darwinator builds the token of a task (src/mach_ipc.c: auid -1, euid, egid,
 * ruid, rgid, pid, asid, pidversion 1) from proc_pidinfo PROC_PIDTBSDINFO; the asid of another process is not known here: the caller's is used.  0 when there is no such process */
static xpc_object_t
handle_of_pid(xpc_object_t peer, int pid)
{
	unsigned int bi[34], tok[8], mine[8], q;

	if (pid <= 0 || !alive(pid) || proc_pidinfo(pid, 3, 0, bi, sizeof bi) < 136) return 0;	/* PROC_PIDTBSDINFO: uid at 20, gid 24, ruid 28, rgid 32 */
	for (q = 0; q < 8; q++) mine[q] = 0;
	xpc_connection_get_audit_token(peer, mine);
	tok[0] = 0xffffffffu; tok[1] = bi[5]; tok[2] = bi[6]; tok[3] = bi[7]; tok[4] = bi[8]; tok[5] = (unsigned int)pid; tok[6] = mine[6]; tok[7] = 1;
	{
		xpc_object_t h = make_handle(pid, bi[5], tok);

		if (keys[pid & 1023].handle) xpc_release(keys[pid & 1023].handle);
		keys[pid & 1023].handle = xpc_retain(h);
		return h;
	}
}

/* the handle of a process that may have ended: 0 when none was ever made */
static xpc_object_t
last_handle(int pid)
{
	return keys[pid & 1023].pid == pid && keys[pid & 1023].handle ? xpc_retain(keys[pid & 1023].handle) : 0;
}

/* "a" "=" "b" in memory of its own */
static char *
join(const char *a, const char *sep, const char *b)
{
	unsigned long na = slen(a), ns = slen(sep), nb = slen(b), i;
	char *r = malloc(na + ns + nb + 1);

	if (!r) return 0;
	for (i = 0; i < na; i++) r[i] = a[i];
	for (i = 0; i < ns; i++) r[na + i] = sep[i];
	for (i = 0; i <= nb; i++) r[na + ns + i] = b[i];
	return r;
}

/*
 * A new process for an application (what Launch Services asks when an application is opened from the Dock or the Finder; the request as captured on pearOS: _context has
 * __overrideExecutablePath, __additionalEnvironment, _identity {_applicationJobLabel}; _arguments, an array of strings without the program's own name, when the caller gives some).  The Mac's runningboardd hands the job to launchd; our launchd takes no jobs while it runs, so the
 * process is made here: as the user who asked (the audit identity of the connection, never one named in the request), with the environment of the request and the window server's socket, in a
 * session of its own; its pid goes into the job's pid file, which gives it the identity of a launchd job (handshake).  Returns the pid, 0 when nothing was started.
 */
static int
spawn_application(xpc_object_t peer, xpc_object_t cx)
{
	static char *envp[256];
	const char *path = xpc_dictionary_get_string(cx, "__overrideExecutablePath"), *label = 0;
	xpc_object_t env = xpc_dictionary_get_value(cx, "__additionalEnvironment"), id = xpc_dictionary_get_value(cx, "_identity");
	unsigned int uid = xpc_connection_get_euid(peer);
	struct rb_passwd *pw = getpwuid(uid);
	xpc_object_t args = xpc_dictionary_get_value(cx, "_arguments");
	char **argv, *user, *home;
	unsigned long na = args && xpc_get_type(args) == (void *)&_xpc_type_array ? xpc_array_get_count(args) : 0, k_arg, nargv = 1;
	__block int n = 0;
	int pid, i;

	if (!path || path[0] != '/' || !pw) { out("runningboardd: launch request without an executable or for an unknown user\n"); return 0; }
	user = join(pw->pw_name, "", ""); home = join(pw->pw_dir, "", "");
	if (id) label = xpc_dictionary_get_string(id, "_applicationJobLabel");
	if (env)
		xpc_dictionary_apply(env, ^int(const char *key, xpc_object_t value) {
			const char *v = xpc_string_get_string_ptr(value);

			if (v && n < 250) envp[n++] = join(key, "=", v);
			return 1;
		});
	/* what launchd gives every job: the libraries and frameworks of this session (iso: rc.d/wsbsd_macstack starts launchd, and with it this daemon, with DYLD_LIBRARY_PATH and
	 * DYLD_FRAMEWORK_PATH).  A request brings the environment of the program that asks, so an application opened from the Dock, the Finder or open would load the dyld cache's
	 * copies; a value of the request wins */
	static const char *const paths[] = { "DYLD_LIBRARY_PATH", "DYLD_FRAMEWORK_PATH" };
	for (int k = 0; k < 2; k++) {
		const char *value = getenv(paths[k]);
		int given = 0;
		for (i = 0; i < n; i++) {
			const char *a = envp[i], *b = paths[k];
			while (*b && *a == *b) { a++; b++; }
			if (!*b && *a == '=') given = 1;
		}
		if (value && !given && n < 250) envp[n++] = join(paths[k], "=", value);
	}
	envp[n++] = join("WS_SOCKET", "=", "/var/run/WindowServer.sock");	/* pearOS: where the window server of this machine listens; a later one wins over one of the request */
	envp[n] = 0;
	/* the strings stay those of the request, which lives until the process has been started */
	if (na > 4096 || !(argv = calloc(na + 2, sizeof *argv))) { out("runningboardd: launch request with too many arguments\n"); return 0; }
	argv[0] = (char *)path;
	for (k_arg = 0; k_arg < na; k_arg++) {
		const char *v = xpc_string_get_string_ptr(xpc_array_get_value(args, k_arg));
		if (v) argv[nargv++] = (char *)v;
	}
	argv[nargv] = 0;
	/* the standard descriptors of the application: nothing to read, its messages to one log (opened here, by root; an application whose 0..2 are closed would get them for the first files it opens) */
	int nul = open("/dev/null", 2 /* O_RDWR */), log = open("/var/log/applications.log", 0x209 /* O_WRONLY | O_CREAT | O_APPEND */, 0644);
	/* the groups are looked up here: between fork and execve only system calls (initgroups asks opendirectory over Mach, which a forked child cannot: it waited for ever) */
	int groups[16], ngroups = 16;
	if (getgrouplist(user, (int)pw->pw_gid, groups, &ngroups) < 0 || ngroups > 16) ngroups = 16;
	pid = fork();
	if (pid == 0) {
		setsid();
		if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(log >= 0 ? log : nul, 2); }
		if (uid != 0 && (setgroups(ngroups, (const unsigned int *)groups) != 0 || setgid(pw->pw_gid) != 0 || setuid(uid) != 0)) _exit(126);
		chdir(home);
		execve(path, argv, envp);
		_exit(127);
	}
	if (nul >= 0) close(nul);
	if (log >= 0) close(log);
	for (i = 0; i < n; i++) free(envp[i]);
	free(user); free(home); free(argv);
	if (pid <= 0) { out("runningboardd: fork failed\n"); return 0; }
	if (label) {
		char *base = join("/var/run/pearos-jobs/", "", label), *file = base ? join(base, "", ".pid") : 0, num[16], rev[16];
		int fd, k = 0, v = pid, m = 0;

		do { rev[k++] = (char)('0' + v % 10); v /= 10; } while (v && k < 15);
		while (k) num[m++] = rev[--k];
		num[m] = 0;
		if (file && (fd = open(file, 0x601 /* O_WRONLY | O_CREAT | O_TRUNC */, 0644)) >= 0) { write(fd, num, (unsigned long)m); close(fd); }
		free(base); free(file);
	}
	out("runningboardd: started "); out(path); out("\n");
	return pid;
}

/* executeLaunchRequest:error: {rbs_argument_0: RBSLaunchRequest {_context: RBSLaunchContext {_identity, _explanation, _requiredExistingProcess: RBSProcessIdentifier {_pid},
 * _managedEndpointLaunchIdentifiers, ...}}}: what FrontBoard sends for the process of a client scene ("FBProcess", an existing process).  The reply of the Mac's daemon is read
 * by -[RBSConnection executeLaunchRequest:] (disassembled): "return-value" the RBSProcessHandle, "assertion-identifier" when the request had attributes,
 * "managed-endpoint-by-launch-identifier" for the managed endpoints.  an existing process gets its handle; a request to open an application starts it (spawn_application) */
static void
launch_request(xpc_object_t peer, xpc_object_t m, xpc_object_t r)
{
	xpc_object_t a = xpc_dictionary_get_value(m, "rbs_argument_0"), cx = a ? xpc_dictionary_get_value(a, "_context") : 0, ex = cx ? xpc_dictionary_get_value(cx, "_requiredExistingProcess") : 0, h;
	int pid = ex ? (int)xpc_dictionary_get_int64(ex, "_pid") : 0;

	if (pid > 0) {
		out("runningboardd: launch request for an existing process\n");
		if ((h = handle_of_pid(peer, pid)) != 0) xpc_dictionary_set_value(r, "return-value", h);
		return;
	}
	if (cx && (pid = spawn_application(peer, cx)) > 0 && (h = handle_of_pid(peer, pid)) != 0)
		xpc_dictionary_set_value(r, "return-value", h);
}

/* ---- state of the daemon (all of it is touched on the queue gq only) ---- */
static dq gq;
#define DICT(o) ((o) && xpc_get_type(o) == (void *)&_xpc_type_dictionary)
enum { NASSERT = 1024, NMON = 256, NWATCH = 256, NEXIT = 256, NPIDS = 4096 };
static struct assertion { xpc_object_t peer, desc; long count; int client, target, invalidating; } as[NASSERT];
static struct monitor { xpc_object_t peer, config; long ident; int seen[64], nseen; } mon[NMON];
static struct watch { xpc_object_t peer; int pid; } wat[NWATCH];
static struct exited { int pid; xpc_object_t context; } ex[NEXIT];
static void *src[NPIDS]; static int srcpid[NPIDS];
static unsigned int nexit;

static unsigned long
put(char *o, unsigned long k, unsigned long max, const char *s)
{
	while (*s && k + 1 < max) o[k++] = *s++;
	o[k] = 0;
	return k;
}

/* as XML text of a keyed archive: & < > escaped */
static unsigned long
put_xml(char *o, unsigned long k, unsigned long max, const char *s)
{
	char one[2] = { 0, 0 };

	for (; *s; s++) {
		one[0] = *s;
		k = put(o, k, max, *s == '&' ? "&amp;" : *s == '<' ? "&lt;" : *s == '>' ? "&gt;" : one);
	}
	return k;
}

static unsigned long
put_num(char *o, unsigned long k, unsigned long max, unsigned long v)
{
	char b[24]; int i = 23;

	b[i] = 0;
	do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v);
	return put(o, k, max, b + i);
}

/* ---- the errors of the Mac's daemon: {bsx_archive: keyed archive of NSError, __RBSXPCError__: {bsx_index: its key}} ----
 * NSKeyedUnarchiver reads XML property lists as well as binary ones; a UID is <dict><key>CF$UID</key><integer>n</integer></dict> */
struct kv { const char *k, *s; int b; const struct err *e; };		/* a string, or (s == 0, e == 0) the boolean b, or the underlying error e */
struct err { const char *domain; long code; const struct kv *info; int n; int argidx; };

struct ar { char o[8192]; unsigned long k; char obj[6144]; unsigned long ok; int nobj; };
#define A(x) (a->ok = put(a->obj, a->ok, sizeof a->obj, x))
static void uid_ref(struct ar *a, int n) { A("<dict><key>CF$UID</key><integer>"); a->ok = put_num(a->obj, a->ok, sizeof a->obj, (unsigned long)n); A("</integer></dict>"); }

/* appends the objects of one NSError; the error itself is object number "at" (the objects are listed in the order of their numbers) */
static void
ar_error(struct ar *a, const struct err *e)
{
	/* at: error, at+1: domain, at+2: userInfo, at+3: NSError class, at+4: NSDictionary class, then per entry key and value, then the underlying error */
	int at = a->nobj, i, keys = at + 5, vals = keys + e->n, under = vals + e->n;

	A("<dict><key>$class</key>"); uid_ref(a, at + 3); A("<key>NSCode</key><integer>"); a->ok = put_num(a->obj, a->ok, sizeof a->obj, (unsigned long)e->code);
	A("</integer><key>NSDomain</key>"); uid_ref(a, at + 1); A("<key>NSUserInfo</key>"); uid_ref(a, at + 2); A("</dict>");
	A("<string>"); A(e->domain); A("</string>");
	A("<dict><key>$class</key>"); uid_ref(a, at + 4); A("<key>NS.keys</key><array>");
	for (i = 0; i < e->n; i++) uid_ref(a, keys + i);
	A("</array><key>NS.objects</key><array>");
	for (i = 0; i < e->n; i++) uid_ref(a, e->info[i].e ? under : vals + i);
	A("</array></dict>");
	A("<dict><key>$classname</key><string>NSError</string><key>$classes</key><array><string>NSError</string><string>NSObject</string></array></dict>");
	A("<dict><key>$classname</key><string>NSDictionary</string><key>$classes</key><array><string>NSDictionary</string><string>NSObject</string></array></dict>");
	for (i = 0; i < e->n; i++) { A("<string>"); A(e->info[i].k); A("</string>"); }
	for (i = 0; i < e->n; i++) {
		if (e->info[i].s) { A("<string>"); a->ok = put_xml(a->obj, a->ok, sizeof a->obj, e->info[i].s); A("</string>"); }
		else if (e->info[i].e) A("<string></string>");
		else if (!__builtin_strcmp(e->info[i].k, "argument-index")) { A("<integer>"); a->ok = put_num(a->obj, a->ok, sizeof a->obj, (unsigned long)e->info[i].b); A("</integer>"); }
		else A(e->info[i].b ? "<true/>" : "<false/>");
	}
	a->nobj = under;
	for (i = 0; i < e->n; i++) if (e->info[i].e) ar_error(a, e->info[i].e);
}

static void
reply_error(xpc_object_t r, const struct err *e)
{
	static struct ar a;
	xpc_object_t ix = xpc_dictionary_create(0, 0, 0);

	a.k = 0; a.ok = 0; a.nobj = 1;
	ar_error(&a, e);
	a.k = put(a.o, a.k, sizeof a.o, "<?xml version=\"1.0\" encoding=\"UTF-8\"?><plist version=\"1.0\"><dict><key>$archiver</key><string>NSKeyedArchiver</string>"
		"<key>$version</key><integer>100000</integer><key>$top</key><dict><key>1</key><dict><key>CF$UID</key><integer>1</integer></dict></dict><key>$objects</key><array><string>$null</string>");
	a.k = put(a.o, a.k, sizeof a.o, a.obj);
	a.k = put(a.o, a.k, sizeof a.o, "</array></dict></plist>");
	xpc_dictionary_set_value(r, "bsx_archive", xpc_data_create(a.o, a.k));
	xpc_dictionary_set_string(ix, "bsx_index", "1");
	xpc_dictionary_set_value(r, "__RBSXPCError__", ix);
}

static void
reply_plain(xpc_object_t r, const char *domain, long code, const char *reason)
{
	struct kv i[] = { { "NSLocalizedFailureReason", reason, 0, 0 } };
	struct err e = { domain, code, i, 1, 0 };

	reply_error(r, &e);
}

static void
reply_nil_argument(xpc_object_t r, const char *method, int index)
{
	struct kv u[] = { { "method-name", method, 0, 0 }, { "NSLocalizedFailureReason", "nil argument when nonnil expected", 0, 0 }, { "argument-index", 0, index, 0 } };
	struct err under = { "RBSXPCCodingErrorDomain", 1, u, 3, 0 };
	struct kv t[] = { { "NSUnderlyingError", 0, 0, &under } };
	struct err e = { "RBSServiceErrorDomain", 3, t, 1, 0 };

	reply_error(r, &e);
}

static int
entitled(xpc_object_t peer, const char *name)
{
	xpc_object_t v = xpc_connection_copy_entitlement_value(peer, name);
	int yes = v && xpc_get_type(v) == (void *)&_xpc_type_bool && xpc_bool_get_value(v);

	if (v) xpc_release(v);
	return yes;
}

static int
pid_entitled(int pid, const char *name)
{
	static unsigned char blob[65536];
	xpc_object_t p, v;
	unsigned int len;
	int yes = 0;

	if (pid <= 0 || csops(pid, 7, blob, sizeof blob) != 0) return 0;
	len = (unsigned int)blob[4] << 24 | blob[5] << 16 | blob[6] << 8 | blob[7];
	if (len <= 8 || len > sizeof blob || !(p = xpc_create_from_plist(blob + 8, len - 8))) return 0;
	if (xpc_get_type(p) == (void *)&_xpc_type_dictionary && (v = xpc_dictionary_get_value(p, name)) != 0)
		yes = xpc_get_type(v) == (void *)&_xpc_type_bool && xpc_bool_get_value(v);
	xpc_release(p);
	return yes;
}

/* 1 when the client has the entitlement; else the refusal of the Mac's daemon is put in r */
static int
need(xpc_object_t peer, xpc_object_t r, const char *name, int permanent)
{
	struct kv i[] = { { "RBSEntitlement", name, 0, 0 }, { "NSLocalizedFailureReason", "Client not entitled", 0, 0 }, { "RBSPermanent", 0, permanent, 0 } };
	struct err e = { "RBSServiceErrorDomain", 1, i, 3, 0 };

	if (entitled(peer, name)) return 1;
	reply_error(r, &e);
	return 0;
}

/* ---- processes ---- */
static int
alive(int pid)
{
	unsigned int bi[34];

	return pid > 0 && proc_pidinfo(pid, 3, 0, bi, sizeof bi) >= 136 && bi[1] != 5 /* SZOMB */;
}

static int
instance_pid(xpc_object_t a)
{
	xpc_object_t id;
	int pid;

	if (!DICT(a)) return 0;
	if ((pid = (int)xpc_dictionary_get_int64(a, "pid")) > 0 || (pid = (int)xpc_dictionary_get_int64(a, "_pid")) > 0) return pid;
	id = xpc_dictionary_get_value(a, "_identity");
	return DICT(id) ? (int)xpc_dictionary_get_int64(id, "_pid") : 0;
}

/* does the process match an RBSProcessPredicateImpl (the classes of RunningBoardServices, as the clients code them) */
static int
matches(int pid, xpc_object_t p, int depth)
{
	const char *c, *s;
	char path[1024], label[256], dir[1024], ident[256];
	unsigned int bi[34];
	xpc_object_t a, x;
	unsigned long i, n;

	if (!DICT(p) || depth > 8 || !(c = xpc_dictionary_get_string(p, "bsx_class"))) return 0;
	if ((x = xpc_dictionary_get_value(p, "_predicate")) && streq(c, "RBSProcessPredicate")) return matches(pid, x, depth + 1);
	if (streq(c, "RBSNotPredicate")) return !matches(pid, xpc_dictionary_get_value(p, "_predicate"), depth + 1);
	if (streq(c, "RBSCompoundAnyPredicate") || streq(c, "RBSCompoundAllPredicate")) {
		int all = c[11] == 'l';	/* RBSCompoundAll / RBSCompoundAny */

		all = streq(c, "RBSCompoundAllPredicate");
		a = xpc_dictionary_get_value(p, "_predicates");
		n = a && xpc_get_type(a) == (void *)&_xpc_type_array ? xpc_array_get_count(a) : 0;
		for (i = 0; i < n; i++)
			if (matches(pid, xpc_array_get_value(a, i), depth + 1) != all) return !all;
		return all;
	}
	if (streq(c, "RBSProcessIdentifierPredicate")) { x = xpc_dictionary_get_value(p, "_identifier"); return DICT(x) && (int)xpc_dictionary_get_int64(x, "_pid") == pid; }
	if (streq(c, "RBSProcessIdentifiersPredicate")) {
		a = xpc_dictionary_get_value(p, "_identifiers");
		n = a && xpc_get_type(a) == (void *)&_xpc_type_array ? xpc_array_get_count(a) : 0;
		for (i = 0; i < n; i++) { x = xpc_array_get_value(a, i); if (DICT(x) && (int)xpc_dictionary_get_int64(x, "_pid") == pid) return 1; }
		return 0;
	}
	if (streq(c, "RBSProcessHandlePredicateImpl")) return (int)xpc_dictionary_get_int64(p, "_pid") == pid;
	if (streq(c, "RBSProcessIdentityPredicate")) {		/* a job is named by its label, any other process by its pid */
		x = xpc_dictionary_get_value(p, "_identity");
		if (!DICT(x)) return 0;
		if ((s = xpc_dictionary_get_string(x, "_jobLabel")) != 0) return job_of(pid, label, sizeof label) && streq(label, s);
		return (int)xpc_dictionary_get_int64(x, "_pid") == pid;
	}
	if (streq(c, "RBSProcessLaunchdJobLabelPredicate")) return (s = xpc_dictionary_get_string(p, "_identifier")) && job_of(pid, label, sizeof label) && streq(label, s);
	if (streq(c, "RBSProcessEUIDPredicate") || streq(c, "RBSProcessAUIDPredicate"))
		return proc_pidinfo(pid, 3, 0, bi, sizeof bi) >= 136 && bi[5] == (unsigned int)xpc_dictionary_get_uint64(p, "_identifier");
	if (proc_pidpath(pid, path, sizeof path) <= 0) return 0;
	/* the paths of a process are those of its bundle: the Mac's daemon matches no path of a plain executable */
	if (streq(c, "RBSProcessExecPathStartsWithPredicate")) {
		if (!bundle_of(path, dir, sizeof dir, ident, sizeof ident)) return 0;
		if (!(s = xpc_dictionary_get_string(p, "_identifier"))) return 0;
		for (i = 0; s[i]; i++) if (path[i] != s[i]) return 0;
		return 1;
	}
	if (streq(c, "RBSProcessBundleIdentifierPredicate") || streq(c, "RBSProcessBundleIdentifiersPredicate")) {
		if (!bundle_of(path, dir, sizeof dir, ident, sizeof ident) || !ident[0]) return 0;
		if ((s = xpc_dictionary_get_string(p, "_identifier")) != 0) return streq(s, ident);
		a = xpc_dictionary_get_value(p, "_identifiers");
		n = a && xpc_get_type(a) == (void *)&_xpc_type_array ? xpc_array_get_count(a) : 0;
		for (i = 0; i < n; i++) if ((s = xpc_string_get_string_ptr(xpc_array_get_value(a, i))) && streq(s, ident)) return 1;
	}
	return 0;
}

static int
matching(xpc_object_t pred, int *out_pids, int max)
{
	static int all[NPIDS];
	int n = proc_listallpids(all, sizeof all), i, k = 0;

	for (i = 0; i < n && i < NPIDS && k < max; i++)
		if (all[i] > 0 && alive(all[i]) && matches(all[i], pred, 0)) out_pids[k++] = all[i];
	return k;
}

static int managed[256]; static unsigned int nmanaged;	/* processes that have had an assertion */
static int was_managed(int pid) { int i; for (i = 0; i < 256; i++) if (managed[i] == pid) return 1; return 0; }

/* ---- RBSProcessState ---- values of the descriptor: 1 the base fields, the others add the termination resistance, tags and assertions */
static xpc_object_t
make_state(xpc_object_t peer, int pid, unsigned long values, int dead)
{
	xpc_object_t st = xpc_dictionary_create(0, 0, 0), c = xpc_dictionary_create(0, 0, 0), h, list = xpc_array_create(0, 0), tags = xpc_array_create(0, 0);
	int i, held = 0, webkit = 0;

	h = dead ? 0 : handle_of_pid(peer, pid);
	if (!h) h = last_handle(pid);
	if (!h && !dead) return 0;		/* gone between the enumeration and here */
	if (!h) {
		h = xpc_dictionary_create(0, 0, 0);
		xpc_dictionary_set_string(h, "bsx_class", "RBSProcessHandle");
		xpc_dictionary_set_uint64(h, "&", handle_key(pid));
	}
	xpc_dictionary_set_value(c, "_process", h);
	xpc_dictionary_set_value(c, "_lastStateChangeTimestamp", xpc_date_create((long)time(0) * 1000000000L));
	xpc_dictionary_set_int64(c, "_debugState", was_managed(pid));
	xpc_dictionary_set_int64(c, "_taskState", dead ? 1 : 2);
	xpc_dictionary_set_int64(c, "_appNapState", 501);
	if (values & ~1UL) {
		for (i = 0; i < NASSERT; i++) {
			xpc_object_t attrs, a, inf;
			unsigned long j, n;

			if (!as[i].desc || as[i].target != pid) continue;
			held++;
			attrs = xpc_dictionary_get_value(as[i].desc, "attributes");
			n = attrs && xpc_get_type(attrs) == (void *)&_xpc_type_array ? xpc_array_get_count(attrs) : 0;
			for (j = 0; j < n; j++) {
				const char *dom, *name, *e;
				char full[320];
				unsigned long k;

				a = xpc_array_get_value(attrs, j);
				if (!DICT(a) || !(dom = xpc_dictionary_get_string(a, "domain")) || !(name = xpc_dictionary_get_string(a, "name"))) continue;
				if (streq(dom, "com.apple.webkit")) webkit = 1;
				k = put(full, 0, sizeof full, dom); k = put(full, k, sizeof full, ":"); put(full, k, sizeof full, name);
				inf = xpc_dictionary_create(0, 0, 0);
				xpc_dictionary_set_string(inf, "bsx_class", "RBSProcessAssertionInfo");
				xpc_dictionary_set_uint64(inf, "t", 2);
				xpc_dictionary_set_uint64(inf, "r", 13);
				xpc_dictionary_set_string(inf, "n", "Domain");
				xpc_dictionary_set_string(inf, "d", full);
				e = xpc_dictionary_get_string(as[i].desc, "explanation");
				xpc_dictionary_set_string(inf, "e", e ? e : "");
				xpc_array_append_value(list, inf);
			}
		}
		if (was_managed(pid)) xpc_dictionary_set_int64(c, "_terminationResistance", 20);
		if (webkit) xpc_array_append_value(tags, xpc_string_create("SupportsBackgroundAudio"));
		if (webkit) xpc_dictionary_set_value(c, "_tags", tags);
		if (held) xpc_dictionary_set_value(c, "_primitiveAssertions", list);
	}
	xpc_dictionary_set_string(st, "bsx_class", "RBSProcessState");
	xpc_dictionary_set_value(st, "_codedState", c);
	return st;
}

/* a message of the daemon to a client */
static void
push(xpc_object_t peer, const char *sel, xpc_object_t a0, xpc_object_t a1)
{
	xpc_object_t m = xpc_dictionary_create(0, 0, 0);

	xpc_dictionary_set_string(m, "rbs_selector", sel);
	xpc_dictionary_set_value(m, "rbs_argument_0", a0);
	if (a1) xpc_dictionary_set_value(m, "rbs_argument_1", a1);
	xpc_connection_send_message(peer, m);
	xpc_release(m);
}

static void watch_exit(int pid);

static unsigned long
config_values(xpc_object_t config)
{
	xpc_object_t d = xpc_dictionary_get_value(config, "_stateDescriptor");

	return DICT(d) ? xpc_dictionary_get_uint64(d, "_values") : 1;
}

static int
monitor_matches(xpc_object_t config, int pid)
{
	xpc_object_t a = xpc_dictionary_get_value(config, "_predicates");
	unsigned long i, n = a && xpc_get_type(a) == (void *)&_xpc_type_array ? xpc_array_get_count(a) : 0;

	for (i = 0; i < n; i++) if (matches(pid, xpc_array_get_value(a, i), 0)) return 1;
	return 0;
}

static void
push_state(struct monitor *m, int pid, int dead)
{
	xpc_object_t l = xpc_array_create(0, 0);

	xpc_object_t st = make_state(m->peer, pid, config_values(m->config), dead);

	if (!st) { xpc_release(l); return; }
	xpc_array_append_value(l, st);
	push(m->peer, "async_observedProcessStatesDidChange:completion:", l, 0);
}

static int
seen(struct monitor *m, int pid)
{
	int i;

	for (i = 0; i < m->nseen; i++) if (m->seen[i] == pid) return i + 1;
	return 0;
}

/* report the processes that match and were not reported yet */
static void
scan(struct monitor *m)
{
	static int all[NPIDS];
	int n = proc_listallpids(all, sizeof all), i;

	for (i = 0; i < n && i < NPIDS && m->nseen < 64; i++)
		if (all[i] > 0 && !seen(m, all[i]) && alive(all[i]) && monitor_matches(m->config, all[i])) {
			m->seen[m->nseen++] = all[i];
			watch_exit(all[i]);
			push_state(m, all[i], 0);
		}
}

static void
notify_state(int pid)
{
	int i;

	for (i = 0; i < NMON; i++) if (mon[i].peer && seen(&mon[i], pid)) push_state(&mon[i], pid, 0);
}

/* launchd starts processes without telling this daemon: look for new ones once a second while somebody monitors */
static void
tick(void)
{
	static int armed;
	int i, any = 0;

	if (armed) return;
	for (i = 0; i < NMON; i++) any |= mon[i].peer != 0;
	if (!any) return;
	armed = 1;
	dispatch_after(dispatch_time(0, 1000000000L), gq, ^{
		int j;

		armed = 0;
		for (j = 0; j < NMON; j++) if (mon[j].peer) scan(&mon[j]);
		tick();
	});
}

/* ---- assertions ---- */
static xpc_object_t
assertion_id(const struct assertion *a)
{
	xpc_object_t id = xpc_dictionary_create(0, 0, 0);

	xpc_dictionary_set_string(id, "bsx_class", "RBSAssertionIdentifier");
	xpc_dictionary_set_int64(id, "clientPid", a->client);
	xpc_dictionary_set_int64(id, "serverPid", getpid());
	xpc_dictionary_set_int64(id, "count", a->count);
	return id;
}

static void
drop_assertion(struct assertion *a)
{
	int target = a->target;

	xpc_release(a->desc);
	a->desc = 0; a->peer = 0;
	notify_state(target);
}

static struct assertion *
find_assertion(xpc_object_t id)
{
	int i;

	for (i = 0; i < NASSERT; i++)
		if (as[i].desc && as[i].count == xpc_dictionary_get_int64(id, "count") && as[i].client == (int)xpc_dictionary_get_int64(id, "clientPid")) return &as[i];
	return 0;
}

/* ---- exits ---- */
static xpc_object_t
exit_context(int pid, xpc_object_t termination)
{
	int i;
	xpc_object_t c;

	for (i = 0; i < NEXIT; i++)
		if (ex[i].context && ex[i].pid == pid) {
			if (termination) xpc_dictionary_set_value(ex[i].context, "_terminationContext", termination);
			return ex[i].context;
		}
	i = nexit++ % NEXIT;
	if (ex[i].context) xpc_release(ex[i].context);
	c = xpc_dictionary_create(0, 0, 0);
	xpc_dictionary_set_string(c, "bsx_class", "RBSProcessExitContext");
	xpc_dictionary_set_int64(c, "_type", 0);
	xpc_dictionary_set_int64(c, "_legacyCode", 0);
	xpc_dictionary_set_value(c, "_timestamp", xpc_date_create((long)time(0) * 1000000000L));
	if (termination) xpc_dictionary_set_value(c, "_terminationContext", termination);
	ex[i].pid = pid; ex[i].context = c;
	return c;
}

static void
exited(int pid)
{
	xpc_object_t ctx = exit_context(pid, 0);
	int i;

	for (i = 0; i < NASSERT; i++)
		if (as[i].desc && as[i].target == pid) {		/* the assertions on a dead process end: its client hears it */
			xpc_object_t l = xpc_array_create(0, 0);

			xpc_array_append_value(l, assertion_id(&as[i]));
			{
				char why[160];
				unsigned long k = put(why, 0, sizeof why, "Assertions were invalidated, count = 1.");

				k = put_num(why, k, sizeof why, (unsigned long)getpid()); k = put(why, k, sizeof why, "-");
				k = put_num(why, k, sizeof why, (unsigned long)as[i].client); k = put(why, k, sizeof why, "-");
				k = put_num(why, k, sizeof why, (unsigned long)as[i].count); put(why, k, sizeof why, ": invalidation reason: 1");
				xpc_object_t m = xpc_dictionary_create(0, 0, 0);
				xpc_object_t ix;

				reply_plain(m, "RBSAssertionErrorDomain", 1, why);	/* bsx_archive of the error; its reference is the second argument */
				ix = xpc_dictionary_get_value(m, "__RBSXPCError__");
				xpc_dictionary_set_value(m, "rbs_argument_1", ix);
				xpc_dictionary_set_string(m, "rbs_selector", "async_assertionsDidInvalidate:withError:");
				xpc_dictionary_set_value(m, "rbs_argument_0", l);
				xpc_dictionary_set_value(m, "__RBSXPCError__", 0);
				xpc_connection_send_message(as[i].peer, m);
				xpc_release(m);
			}
			drop_assertion(&as[i]);
		}
	for (i = 0; i < NWATCH; i++)
		if (wat[i].peer && wat[i].pid == pid) {
			xpc_object_t id = xpc_dictionary_create(0, 0, 0);

			xpc_dictionary_set_string(id, "bsx_class", "RBSProcessIdentifier");
			xpc_dictionary_set_int64(id, "_pid", pid);
			push(wat[i].peer, "async_processDidExit:withContext:", id, ctx);
			wat[i].peer = 0;
		}
	for (i = 0; i < NMON; i++) {
		int at;

		if (!mon[i].peer || !(at = seen(&mon[i], pid))) continue;
		mon[i].seen[at - 1] = mon[i].seen[--mon[i].nseen];
		push_state(&mon[i], pid, 1);
	}
}

static void
watch_exit(int pid)
{
	int i, f = -1;
	void *s;

	for (i = 0; i < NPIDS; i++) {
		if (src[i] && srcpid[i] == pid) return;
		if (!src[i] && f < 0) f = i;
	}
	if (f < 0 || !(s = dispatch_source_create(&_dispatch_source_type_proc, (unsigned long)pid, 0x80000000UL /* DISPATCH_PROC_EXIT */, gq))) return;
	src[f] = s; srcpid[f] = pid;
	dispatch_source_set_event_handler(s, ^{
		dispatch_source_cancel(s);
		src[f] = 0;
		exited(pid);
		dispatch_release(s);
	});
	dispatch_resume(s);
}

static void
peer_gone(xpc_object_t peer)
{
	int i;

	for (i = 0; i < NMON; i++) if (mon[i].peer == peer) { mon[i].peer = 0; xpc_release(mon[i].config); }
	for (i = 0; i < NWATCH; i++) if (wat[i].peer == peer) wat[i].peer = 0;
	for (i = 0; i < NASSERT; i++) if (as[i].desc && as[i].peer == peer) drop_assertion(&as[i]);
}

/* an RBSAssertionDescriptor whose attributes are all RBSDomainAttribute of the domain com.apple.webkit */
static int
webkit_only_assertion(xpc_object_t desc)
{
	xpc_object_t attrs;
	unsigned long i, n;

	if (!desc || xpc_get_type(desc) != (void *)&_xpc_type_dictionary) return 0;
	attrs = xpc_dictionary_get_value(desc, "attributes");
	if (!attrs || (n = xpc_array_get_count(attrs)) == 0) return 0;
	for (i = 0; i < n; i++) {
		xpc_object_t a = xpc_array_get_value(attrs, i);
		const char *cls = a && xpc_get_type(a) == (void *)&_xpc_type_dictionary ? xpc_dictionary_get_string(a, "bsx_class") : 0;
		const char *dom = cls ? xpc_dictionary_get_string(a, "domain") : 0;

		if (!cls || !streq(cls, "RBSDomainAttribute") || !dom || !streq(dom, "com.apple.webkit")) return 0;
	}
	return 1;
}

/* ---- the selectors ---- */
static void
acquire(xpc_object_t peer, xpc_object_t a, xpc_object_t r)
{
	xpc_object_t t, p;
	int i, pid;
	static long count;

	if (!DICT(a)) { reply_nil_argument(r, "acquireAssertionWithDescriptor:error:", 0); return; }
	t = xpc_dictionary_get_value(a, "target");
	p = DICT(t) ? xpc_dictionary_get_value(t, "processIdentifier") : 0;
	pid = DICT(p) ? (int)xpc_dictionary_get_int64(p, "_pid") : 0;
	if (pid > 0 && !alive(pid)) {
		char why[96];
		unsigned long k = put(why, 0, sizeof why, "Specified target process ");

		k = put_num(why, k, sizeof why, (unsigned long)pid); put(why, k, sizeof why, " does not exist");
		reply_plain(r, "RBSAssertionErrorDomain", 2, why);
		return;
	}
	/* the domain com.apple.webkit: the originator or the target has com.apple.runningboard.assertions.webkit (WebKit's processes have it, so a plain
	 * program with a WKWebView is granted); everything else needs the roles entitlement */
	if (!entitled(peer, "com.apple.private.runningboard.roles")) {
		if (!webkit_only_assertion(a)) { reply_plain(r, "RBSServiceErrorDomain", 1, "Originator doesn't have entitlement com.apple.private.runningboard.roles"); return; }
		if (!entitled(peer, "com.apple.runningboard.assertions.webkit") && !pid_entitled(pid, "com.apple.runningboard.assertions.webkit")) {
			reply_plain(r, "RBSServiceErrorDomain", 1, "(target is not running or doesn't have entitlement com.apple.runningboard.assertions.webkit AND originator doesn't have entitlement com.apple.runningboard.assertions.webkit)");
			return;
		}
	}
	for (i = 0; i < NASSERT && as[i].desc; i++) ;
	if (i == NASSERT) { reply_plain(r, "RBSServiceErrorDomain", 2, "Too many assertions"); return; }
	if (pid > 0 && !was_managed(pid)) managed[nmanaged++ % 256] = pid;
	as[i].peer = peer; as[i].desc = xpc_retain(a); as[i].client = xpc_connection_get_pid(peer); as[i].target = pid; as[i].count = ++count; as[i].invalidating = 0;
	if (pid > 0) watch_exit(pid);
	xpc_dictionary_set_value(r, "return-value", assertion_id(&as[i]));
	notify_state(pid);
}

static void
terminate(xpc_object_t peer, xpc_object_t m, xpc_object_t r)
{
	xpc_object_t a = xpc_dictionary_get_value(m, "rbs_argument_0"), pred, ctx;
	static int pids[256];
	int n, i, me = xpc_connection_get_pid(peer);
	unsigned int uid = xpc_connection_get_euid(peer), bi[34];

	if (!need(peer, r, "com.apple.runningboard.terminateprocess", 1)) return;
	if (!DICT(a) || !(pred = xpc_dictionary_get_value(a, "_predicate"))) { reply_nil_argument(r, "executeTerminateRequest:identifier:error:", 0); return; }
	ctx = xpc_dictionary_get_value(a, "_context");
	n = matching(pred, pids, 256);
	if (n == 0) {
		xpc_dictionary_set_value(r, "return-value", xpc_bool_create(0));
		reply_plain(r, "RBSRequestErrorDomain", 3, "No such process found");
		return;
	}
	for (i = 0; i < n; i++) {
		/* a client ends processes of its own user only, never the daemon or launchd */
		if (pids[i] <= 1 || pids[i] == getpid() || (uid && (proc_pidinfo(pids[i], 3, 0, bi, sizeof bi) < 136 || bi[5] != uid))) continue;
		if (pids[i] == me) continue;
		exit_context(pids[i], DICT(ctx) ? ctx : 0);
		watch_exit(pids[i]);
		kill(pids[i], 9);
	}
	xpc_dictionary_set_value(r, "return-value", xpc_bool_create(1));
}

static void
serve(xpc_object_t peer, xpc_object_t m)
{
	const char *sel = xpc_dictionary_get_string(m, "rbs_selector");
	xpc_object_t a = xpc_dictionary_get_value(m, "rbs_argument_0"), r = xpc_dictionary_create_reply(m), v;
	int i, n, pid;

	if (!sel) sel = "";
	/* messages without a reply */
	if (streq(sel, "async_invalidateAssertionWithIdentifier:")) {
		struct assertion *x = DICT(a) ? find_assertion(a) : 0;

		if (x) x->invalidating = 1;
	} else if (streq(sel, "async_unsubscribeFromProcessStateChangesWithIdentifier:")) {
		for (i = 0; i < NMON; i++)
			if (mon[i].peer == peer && a && mon[i].ident == xpc_int64_get_value(a)) { mon[i].peer = 0; xpc_release(mon[i].config); }
	}
	if (!r) return;
	if (streq(sel, "handshakeWithRequest:")) { handshake(peer, r); watch_exit(xpc_connection_get_pid(peer)); }
	else if (streq(sel, "saveEndowment:withError:")) xpc_dictionary_set_value(r, "return-value", xpc_bool_create(1));
	else if (streq(sel, "executeLaunchRequest:error:")) {
		launch_request(peer, m, r);
		for (i = 0; i < NMON; i++) if (mon[i].peer) scan(&mon[i]);
	} else if (streq(sel, "lookupHandleForPredicate:error:")) {
		static int pids[2];

		if (!need(peer, r, "com.apple.runningboard.process-state", 0)) ;
		else if (!DICT(a)) reply_nil_argument(r, sel, 0);
		else if ((n = matching(a, pids, 2)) == 1 && (v = handle_of_pid(peer, pids[0]))) xpc_dictionary_set_value(r, "return-value", v);
		else if (n == 0) reply_plain(r, "RBSRequestErrorDomain", 3, "Process is no longer running");
	} else if (streq(sel, "lookupHandleForKey:error:")) {
		if (!a || xpc_get_type(a) != (void *)&_xpc_type_int64) reply_nil_argument(r, sel, 0);
		else {
			pid = (int)(((unsigned long)xpc_int64_get_value(a) >> 32) & 0x3fffffffUL);
			if ((v = handle_of_pid(peer, pid)) || (v = last_handle(pid))) xpc_dictionary_set_value(r, "return-value", v);
		}
	} else if (streq(sel, "lookupProcessName:error:")) {
		char path[1024], *base = path, *q;

		if (!entitled(peer, "com.apple.runningboard.process-state")) ;
		else if (!a || xpc_get_type(a) != (void *)&_xpc_type_int64) reply_nil_argument(r, sel, 0);
		else if (proc_pidpath((int)xpc_int64_get_value(a), path, sizeof path) > 0) {
			for (q = path; *q; q++) if (*q == '/') base = q + 1;
			xpc_dictionary_set_string(r, "return-value", base);
		}
	} else if (streq(sel, "statesForPredicate:descriptor:error:")) {
		static int pids[NPIDS];
		xpc_object_t d = xpc_dictionary_get_value(m, "rbs_argument_1");

		if (!need(peer, r, "com.apple.runningboard.process-state", 0)) ;
		else if (!DICT(a)) reply_nil_argument(r, sel, 0);
		else {
			v = xpc_array_create(0, 0);
			n = matching(a, pids, NPIDS);
			for (i = 0; i < n; i++) {
				xpc_object_t st = make_state(peer, pids[i], DICT(d) ? xpc_dictionary_get_uint64(d, "_values") : 1, 0);

				if (st) xpc_array_append_value(v, st);
			}
			xpc_dictionary_set_value(r, "return-value", v);
		}
	} else if (streq(sel, "void_subscribeToProcessStateChangesWithConfiguration:error:")) {
		if (!need(peer, r, "com.apple.runningboard.process-state", 0)) ;
		else if (!DICT(a)) reply_nil_argument(r, sel, 0);
		else {
			long ident = xpc_dictionary_get_int64(a, "_identifier");

			for (i = 0; i < NMON; i++) if (mon[i].peer == peer && mon[i].ident == ident) { mon[i].peer = 0; xpc_release(mon[i].config); }
			for (i = 0; i < NMON && mon[i].peer; i++) ;
			if (i < NMON) {
				mon[i].peer = peer; mon[i].config = xpc_retain(a); mon[i].ident = ident; mon[i].nseen = 0;
				xpc_connection_send_message(peer, r); xpc_release(r);
				scan(&mon[i]);
				tick();
				return;
			}
		}
	} else if (streq(sel, "subscribeToProcessDeath:error:")) {
		pid = DICT(a) ? (int)xpc_dictionary_get_int64(a, "_pid") : 0;
		for (i = 0; i < NWATCH && wat[i].peer; i++) ;
		if (i < NWATCH && pid > 0) {
			wat[i].peer = peer; wat[i].pid = pid;
			if (alive(pid)) watch_exit(pid);
			else { xpc_connection_send_message(peer, r); xpc_release(r); exited(pid); return; }
		}
	} else if (streq(sel, "acquireAssertionWithDescriptor:error:")) acquire(peer, a, r);
	else if (streq(sel, "void_invalidateAssertionWithIdentifier:error:")) {
		struct assertion *x = DICT(a) ? find_assertion(a) : 0;

		if (x) drop_assertion(x);
		else reply_plain(r, "RBSRequestErrorDomain", 5, "Assertion invalidation request failed");
	} else if (streq(sel, "assertionDescriptorsWithFlattenedAttributes:error:")) {
		if (need(peer, r, "com.apple.runningboard.listallassertions", 1)) {
			v = xpc_array_create(0, 0);
			for (i = 0; i < NASSERT; i++) {
				xpc_object_t c;

				if (!as[i].desc) continue;
				c = xpc_copy(as[i].desc);
				xpc_dictionary_set_value(c, "identifier", assertion_id(&as[i]));
				xpc_array_append_value(v, c);
			}
			xpc_dictionary_set_value(r, "return-value", v);
		}
	} else if (streq(sel, "executeTerminateRequest:identifier:error:")) terminate(peer, m, r);
	else if (streq(sel, "limitationsForInstance:error:")) {
		if (!instance_pid(a)) reply_nil_argument(r, sel, 0);
		else {
			v = xpc_dictionary_create(0, 0, 0);
			xpc_dictionary_set_string(v, "bsx_class", "RBSProcessLimitations");
			xpc_dictionary_set_double(v, "_runTime", 0.0);
			xpc_dictionary_set_value(r, "return-value", v);
		}
	} else if (streq(sel, "lastExitContextForInstance:error:")) {
		if (!(pid = instance_pid(a))) reply_nil_argument(r, sel, 0);
		else {
			for (i = 0; i < NEXIT && !(ex[i].context && ex[i].pid == pid); i++) ;
			if (i < NEXIT) v = xpc_retain(ex[i].context);
			else {
				v = xpc_dictionary_create(0, 0, 0);
				xpc_dictionary_set_string(v, "bsx_class", "RBSProcessExitContext");
				xpc_dictionary_set_int64(v, "_type", 0);
				xpc_dictionary_set_int64(v, "_legacyCode", 0);
			}
			xpc_dictionary_set_value(r, "return-value", v);
		}
	} else if (streq(sel, "isIdentityAnAngel:withError:")) {
		const char *c = DICT(a) ? xpc_dictionary_get_string(a, "bsx_class") : 0;

		if (!c) reply_nil_argument(r, sel, 0);
		else {
			xpc_dictionary_set_value(r, "return-value", xpc_bool_create(0));
			if (streq(c, "RBSOpaqueProcessIdentity")) reply_plain(r, "RBSRequestErrorDomain", 1, "Information request not supported for this identity");
		}
	} else if (streq(sel, "lookupPortForIdentifier:error:")) {
		unsigned int tok[8], bi[34], port = 0;

		pid = DICT(a) ? (int)xpc_dictionary_get_int64(a, "_pid") : 0;
		if (!need(peer, r, "com.apple.runningboard.process-state", 0)) ;
		else if (proc_pidinfo(pid, 3, 0, bi, sizeof bi) >= 136 && task_name_for_pid(mach_task_self_, pid, &port) == 0 && port) {
			xpc_object_t at = xpc_dictionary_create(0, 0, 0), po = xpc_dictionary_create(0, 0, 0);

			tok[0] = 0xffffffffu; tok[1] = bi[5]; tok[2] = bi[6]; tok[3] = bi[7]; tok[4] = bi[8]; tok[5] = (unsigned int)pid; tok[6] = 0; tok[7] = 1;
			v = xpc_dictionary_create(0, 0, 0);
			xpc_dictionary_set_string(v, "bsx_class", "RBSMachPortTaskNameRight");
			xpc_dictionary_set_int64(v, "_pid", pid);
			xpc_dictionary_set_string(at, "bsx_class", "RBSAuditToken");
			xpc_dictionary_set_value(at, "_auditToken", xpc_data_create(tok, 32));
			xpc_dictionary_set_value(v, "_auditToken", at);
			xpc_dictionary_set_string(po, "bsx_class", "RBSMachPort");
			xpc_dictionary_set_value(po, "_port", xpc_mach_send_create(port));
			xpc_dictionary_set_value(v, "_port", po);
			xpc_dictionary_set_value(r, "return-value", v);
		}
	} else if (streq(sel, "identifiersForStateCaptureSubsystemsWithError:")) {
		static const char *const sub[] = { "domain", "throttleBestEffort", "coalitions", "bundles", "processMonitor", "originatorpids", "power", "entitlements", "assertion", "process", "connection" };

		if (need(peer, r, "com.apple.runningboard.statecapture", 1)) {
			v = xpc_array_create(0, 0);
			for (i = 0; i < 11; i++) xpc_array_append_value(v, xpc_string_create(sub[i]));
			xpc_dictionary_set_value(r, "return-value", v);
		}
	} else if (streq(sel, "captureStateForSubsystem:error:")) {
		if (need(peer, r, "com.apple.runningboard.statecapture", 1)) xpc_dictionary_set_string(r, "return-value", "");
	} else if (streq(sel, "busyExtensionInstancesFromSet:error:")) reply_nil_argument(r, sel, 0);	/* what the Mac answers a set of processes that are not extensions */
	else if (streq(sel, "hostProcessForInstance:error:") || streq(sel, "infoPlistResultForInstance:forKeys:error:")) {
		if (!instance_pid(a)) reply_nil_argument(r, sel, sel[0] == 'i');		/* an empty reply for a process that is no extension */
	} else if (streq(sel, "preventLaunchPredicatesWithError:") || (sel[0] == 'v' && sel[1] == 'o' && sel[2] == 'i' && sel[3] == 'd' && sel[4] == '_')) ;
	else if (!streq(sel, "async_invalidateAssertionWithIdentifier:") && !streq(sel, "async_unsubscribeFromProcessStateChangesWithIdentifier:")) {
		out("runningboardd: not served: "); out(sel); out("\n");
		{ char *d = xpc_copy_description(m); if (d) { out(d); out("\n"); free(d); } }
		reply_plain(r, "RBSServiceErrorDomain", 501, "The server has no implementation for this message");
	}
	xpc_connection_send_message(peer, r);
	xpc_release(r);
}

static void
listen_on(const char *name, dq q)
{
	xpc_object_t l = xpc_connection_create_mach_service(name, q, 1);

	xpc_connection_set_event_handler(l, ^(xpc_object_t peer) {
		if (xpc_get_type(peer) != (void *)&_xpc_type_connection) return;
		xpc_retain(peer);
		xpc_connection_set_target_queue(peer, gq);
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_get_type(m) == (void *)&_xpc_type_dictionary) serve(peer, m);
			else { peer_gone(peer); xpc_release(peer); }
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(l);
}

int
main(int argc, char **argv)
{
	dq q = dispatch_queue_create("com.apple.runningboard", 0);

	gq = q;

	signal(20 /* SIGCHLD */, (void (*)(int))1 /* SIG_IGN: the applications it starts leave no zombies */);

	if (argc > 1) {		/* names given (test/mac.sh: a job beside the Mac's own, which serves the names of the Mac): serve those only */
		int i;

		for (i = 1; i < argc; i++) listen_on(argv[i], q);
		out("runningboardd: serving the names given\n");
	} else {
		listen_on("com.apple.runningboard", q);
		listen_on("com.apple.runningboard.resource_notify", q);
		out("runningboardd: serving com.apple.runningboard\n");
	}
	dispatch_main();
	return 0;
}
