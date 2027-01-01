/*
 * What pid1.c and plist.c use of the system when they are built into the Mach-O launchd: declarations and structures of Darwin, written here as in
 * ../launchd.c (no header of Apple's).  x86_64.  License: BSD-2-Clause.
 */
#ifndef PID1_DARWIN_H
#define PID1_DARWIN_H

#include <stdarg.h>
#include <stddef.h>

typedef long time_t, ssize_t, off_t;
typedef int pid_t;
typedef unsigned int uid_t, gid_t;
typedef unsigned short mode_t;

#ifndef __unused
#define	__unused	__attribute__((unused))
#endif
#ifndef __DECONST
#define	__DECONST(t, v)	((t)(unsigned long)(v))
#endif
#ifndef nitems
#define	nitems(a)	(sizeof(a) / sizeof((a)[0]))
#endif

extern int *__error(void);
#define	errno		(*__error())
#define	EINTR		4

extern void *malloc(size_t), *calloc(size_t, size_t), *realloc(void *, size_t), *memcpy(void *, const void *, size_t);
extern void exit(int) __attribute__((noreturn)), _exit(int) __attribute__((noreturn)), free(void *), qsort(void *, size_t, size_t, int (*)(const void *, const void *));
extern size_t strlen(const char *);
extern int strcmp(const char *, const char *), strncmp(const char *, const char *, size_t);
extern char *strdup(const char *), *strerror(int), *strsep(char **, const char *), *strchr(const char *, int), *strstr(const char *, const char *);
extern long strtol(const char *, char **, int);
extern long long strtoll(const char *, char **, int);

typedef struct FILE FILE;
extern FILE *__stdoutp, *__stderrp;
#define	stdout	__stdoutp
#define	stderr	__stderrp
extern int printf(const char *, ...), fprintf(FILE *, const char *, ...), fflush(FILE *);
extern int snprintf(char *, size_t, const char *, ...), vsnprintf(char *, size_t, const char *, va_list);

struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; long tm_gmtoff; char *tm_zone; };
struct timespec { time_t tv_sec; long tv_nsec; };
#define	CLOCK_UPTIME	8	/* CLOCK_UPTIME_RAW */
extern int clock_gettime(int, struct timespec *);
extern time_t time(time_t *), mktime(struct tm *);
extern struct tm *localtime(const time_t *), *localtime_r(const time_t *, struct tm *);
extern size_t strftime(char *, size_t, const char *, const struct tm *);
extern void tzset(void);

#define	O_RDONLY	0
#define	O_WRONLY	1
#define	O_RDWR		2
#define	O_NONBLOCK	4
#define	O_APPEND	8
#define	O_CREAT		0x200
#define	O_NOCTTY	0x20000
#define	O_CLOEXEC	0x1000000
#define	F_GETFD		1
#define	TIOCSCTTY	0x20007461UL
extern int open(const char *, int, ...), fcntl(int, int, ...), ioctl(int, unsigned long, ...), close(int), dup2(int, int);
extern ssize_t read(int, void *, size_t), write(int, const void *, size_t);

extern pid_t fork(void), getpid(void), setsid(void), waitpid(pid_t, int *, int);
extern int execv(const char *, char *const *), execl(const char *, const char *, ...), chdir(const char *), revoke(const char *);
extern int setenv(const char *, const char *, int), setlogin(const char *), setuid(uid_t), setgid(gid_t), initgroups(const char *, int);
extern int kill(pid_t, int), usleep(unsigned int), pause(void), reboot(int);
extern unsigned int sleep(unsigned int);
extern void sync(void);
extern mode_t umask(mode_t);
extern int setpriority(int, unsigned int, int);
#define	PRIO_PROCESS	0
#define	WNOHANG		1
#define	WIFEXITED(s)	(((s) & 0x7f) == 0)
#define	WEXITSTATUS(s)	(((s) >> 8) & 0xff)
#define	WIFSIGNALED(s)	(((s) & 0x7f) != 0x7f && ((s) & 0x7f) != 0)
#define	WTERMSIG(s)	((s) & 0x7f)

#define	RB_AUTOBOOT	0
#define	RB_HALT		0x08	/* a Mac is powered off by it */
#define	RB_POWEROFF	0
#define	RB_POWERCYCLE	0

#define	SIGHUP		1
#define	SIGINT		2
#define	SIGEMT		7
#define	SIGKILL		9
#define	SIGALRM		14
#define	SIGTERM		15
#define	SIGTSTP		18
#define	SIGCONT		19
#define	SIGCHLD		20
#define	SIGWINCH	28
#define	SIGINFO		29
#define	SIGUSR1		30
#define	SIGUSR2		31
#define	NSIG		32
#define	SIG_DFL		((void (*)(int))0)
#define	SIG_SETMASK	3
typedef unsigned int sigset_t;
struct sigaction { void (*sa_handler)(int); sigset_t sa_mask; int sa_flags; };
extern int sigaction(int, const struct sigaction *, struct sigaction *), sigprocmask(int, const sigset_t *, sigset_t *);
extern void (*signal(int, void (*)(int)))(int);

struct rlimit { unsigned long rlim_cur, rlim_max; };
#define	RLIMIT_CPU	0
#define	RLIMIT_FSIZE	1
#define	RLIMIT_DATA	2
#define	RLIMIT_STACK	3
#define	RLIMIT_CORE	4
#define	RLIMIT_RSS	5
#define	RLIMIT_MEMLOCK	6
#define	RLIMIT_NPROC	7
#define	RLIMIT_NOFILE	8
extern int getrlimit(int, struct rlimit *), setrlimit(int, const struct rlimit *) __asm("_setrlimit");

struct passwd { char *pw_name, *pw_passwd; uid_t pw_uid; gid_t pw_gid; time_t pw_change; char *pw_class, *pw_gecos, *pw_dir, *pw_shell; time_t pw_expire; };
extern struct passwd *getpwnam(const char *), *getpwuid(uid_t);

struct stat { unsigned int pad0[2]; unsigned long pad1[16]; };	/* only its existence is asked for (144 bytes) */
extern int stat(const char *, struct stat *) __asm("_stat$INODE64");
struct dirent { unsigned long d_ino, d_seekoff; unsigned short d_reclen, d_namlen; unsigned char d_type; char d_name[1024]; };
typedef struct DIR DIR;
extern DIR *opendir(const char *) __asm("_opendir$INODE64");
extern struct dirent *readdir(DIR *) __asm("_readdir$INODE64");
extern int closedir(DIR *);
extern int sysctlbyname(const char *, void *, size_t *, void *, size_t);
extern char ***_NSGetEnviron(void);

#endif
