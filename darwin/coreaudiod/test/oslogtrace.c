/* oslogtrace: with DYLD_INSERT_LIBRARIES, what a program says to os_log goes to stderr (pearOS has no logd): the format and the first bytes of the arguments.  A debugging tool.  BSD-2-Clause. */
typedef unsigned int u32;
extern void _os_log_impl(void *dso, void *log, int type, const char *fmt, unsigned char *buf, u32 size);
extern void _os_log_error_impl(void *dso, void *log, int type, const char *fmt, unsigned char *buf, u32 size);
extern _Bool os_log_type_enabled(void *log, int type);
extern int snprintf(char *s, unsigned long n, const char *fmt, ...);
extern long write(int fd, const void *buf, unsigned long n);

static void
say(int type, const char *fmt, const unsigned char *buf, u32 size)
{
	char line[700];
	int n = snprintf(line, sizeof(line), "oslog %d: %s |", type, fmt);
	u32 i;

	for (i = 0; i < size && i < 96 && n < (int)sizeof(line) - 4; i++)
		n += snprintf(line + n, sizeof(line) - (unsigned long)n, " %02x", buf[i]);
	line[n++] = '\n';
	write(2, line, (unsigned long)n);
}

static void my_log(void *d, void *l, int t, const char *f, unsigned char *b, u32 s) { (void)d; (void)l; say(t, f, b, s); }
static void my_error(void *d, void *l, int t, const char *f, unsigned char *b, u32 s) { (void)d; (void)l; say(t, f, b, s); }
static _Bool my_enabled(void *l, int t) { (void)l; (void)t; return (1); }

/* and every C++ exception as it is thrown: its type and, for a CAException, the status */
extern void __cxa_throw(void *obj, void *type, void (*dtor)(void *)) __attribute__((noreturn));
static __attribute__((noreturn)) void
my_throw(void *obj, void *type, void (*dtor)(void *))
{
	char line[800];
	const char *name = ((const char **)type)[1];
	int n;

	if (name[0] == 'S' && name[1] == 't')	/* the std errors keep their message after the vtable */
		n = snprintf(line, sizeof(line), "throw %s: %.200s\n", name, ((const char **)obj)[1]);
	else
		n = snprintf(line, sizeof(line), "throw %s 0x%x\n", name, ((const u32 *)obj)[2]);

	write(2, line, (unsigned long)n);
	{	/* where from: the chain of frame pointers, with the address of a known symbol to take the slide of the cache */
		void **fp = __builtin_frame_address(0);
		int i;

		n = snprintf(line, sizeof(line), "  frames (os_log at %p):", (void *)_os_log_impl);
		for (i = 0; i < 24 && fp && fp[1]; i++, fp = fp[0])
			n += snprintf(line + n, sizeof(line) - (unsigned long)n, " %p", fp[1]);
		line[n++] = '\n';
		write(2, line, (unsigned long)n);
	}
	__cxa_throw(obj, type, dtor);
}

#define INTERPOSE(n, mine, theirs) __attribute__((used)) static struct { const void *a, *b; } n __attribute__((section("__DATA,__interpose"))) = { (const void *)mine, (const void *)theirs };
INTERPOSE(i1, my_log, _os_log_impl)
INTERPOSE(i2, my_error, _os_log_error_impl)
INTERPOSE(i3, my_enabled, os_log_type_enabled)
INTERPOSE(i4, my_throw, __cxa_throw)

/* and the files it looks for and does not find */
extern int open(const char *path, int flags, ...);
extern int stat(const char *path, void *buf) __asm("_stat$INODE64");

static void
missing(const char *what, const char *path)
{
	char line[600];
	int n = snprintf(line, sizeof(line), "%s missing: %.500s\n", what, path);

	write(2, line, (unsigned long)n);
}

static int
my_open(const char *path, int flags, int mode)
{
	int fd = open(path, flags, mode);

	if (fd < 0 && path[0] == '/')
		missing("open", path);
	return (fd);
}

static int
my_stat(const char *path, void *buf)
{
	int r = stat(path, buf);

	if (r && path[0] == '/')
		missing("stat", path);
	return (r);
}
INTERPOSE(i5, my_open, open)
INTERPOSE(i6, my_stat, stat)
extern void CAAssertRtn(const char *file, int line, const char *fmt, ...);
static void
my_assert(const char *file, int line, const char *fmt, const char *a, const char *b)
{
	char l[600];
	int n = snprintf(l, sizeof(l), "CAAssert %s:%d: ", file, line);

	n += snprintf(l + n, sizeof(l) - (unsigned long)n, fmt, a, b);
	l[n++] = '\n';
	write(2, l, (unsigned long)n);
	CAAssertRtn(file, line, "%s", "traced");
}
INTERPOSE(i7, my_assert, CAAssertRtn)
