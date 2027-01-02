/*
 * ViewBridgeAuxiliary: the XPC service of ViewBridge.framework through which a view service and its host find each other.  The program only loads
 * ViewBridge and runs its ViewBridgeAuxiliaryMain, as Apple's program (macOS 26.7.2, x86_64: dlopen of this path with mode 0x105, a log line
 * "<pid> <path>" to com.apple.ViewBridge / aux_bootstrap, dlsym, tail call; 1 and dlerror in the log when either fails).  Ours writes to standard
 * error instead of os_log.  SPDX-License-Identifier: BSD-2-Clause
 */
extern void *dlopen(const char *path, int mode);
extern void *dlsym(void *handle, const char *name);
extern char *dlerror(void);
extern int dprintf(int fd, const char *format, ...);
extern int getpid(void);

#define	VIEWBRIDGE	"/System/Library/PrivateFrameworks/ViewBridge.framework/ViewBridge"

int
main(int argc, char **argv)
{
	int (*run)(int, char **);
	void *lib = dlopen(VIEWBRIDGE, 0x105);	/* RTLD_LAZY | RTLD_LOCAL | RTLD_FIRST */

	if (lib != 0) {
		dprintf(2, "%d %s\n", getpid(), VIEWBRIDGE);
		run = (int (*)(int, char **))dlsym(lib, "ViewBridgeAuxiliaryMain");
		if (run != 0)
			return run(argc, argv);
	}
	dprintf(2, "%s\n", dlerror());
	return 1;
}
