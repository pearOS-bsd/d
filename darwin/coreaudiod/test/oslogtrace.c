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

	for (i = 0; i < size && i < 40 && n < (int)sizeof(line) - 4; i++)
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
	char line[300];
	int n = snprintf(line, sizeof(line), "throw %s 0x%x\n", ((const char **)type)[1], ((const u32 *)obj)[2]);

	write(2, line, (unsigned long)n);
	__cxa_throw(obj, type, dtor);
}

#define INTERPOSE(n, mine, theirs) __attribute__((used)) static struct { const void *a, *b; } n __attribute__((section("__DATA,__interpose"))) = { (const void *)mine, (const void *)theirs };
INTERPOSE(i1, my_log, _os_log_impl)
INTERPOSE(i2, my_error, _os_log_error_impl)
INTERPOSE(i3, my_enabled, os_log_type_enabled)
INTERPOSE(i4, my_throw, __cxa_throw)
